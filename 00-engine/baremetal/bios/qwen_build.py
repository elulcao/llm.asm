"""Assemble the shared SSE2 modules into the flat BIOS address space."""

import argparse
import os
import re
import secrets
import shutil
import stat
import struct
import subprocess
import sys
import zlib
from pathlib import Path

BUILD = Path("build/qwen")
SHARED = Path("../../shared")
MODEL_LBA = 2048
NATIVE_CONTEXT = 32768  # Qwen3 trained window; the converted file header may state less and is patched in the image
CONTEXT = int(re.search(r"^%define QWEN_CONTEXT\s+(\d+)", Path("bios/bios.inc").read_text(), re.M).group(1))  # single source: bios.inc
PROFILES = {
    (1024, 3072, 28, 16): "0.6B",
    (2048, 6144, 28, 16): "1.7B",
    (2560, 9728, 36, 32): "4B",
}
VOCAB = 151936
STRIDE = 4*(1024*2 + 128*2) + (4096+6144)*1088 + 1024*(2176+3264)


def read_t5500_token(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, "rb") as handle:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
            raise ValueError("The T5500 token file must be private and owned by the build user.")
        data = handle.read(34)
        if not re.fullmatch(rb"[0-9a-f]{32}\n?", data):
            raise ValueError("Invalid T5500 token file.")
        return data.strip().decode("ascii")


def t5500_token(path):
    try:
        fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    except FileExistsError:
        return read_t5500_token(path)
    with os.fdopen(fd, "w") as handle:
        token = secrets.token_hex(16)
        handle.write(token + "\n")
    return token


def shared_code(tuned):
    with (BUILD / "shared.inc").open("w") as out:
        for name in ("math", "matmul_sse2", "pretok", "tokenizer", "transformer"):
            lines = subprocess.check_output([
                "nasm", "-E", "-f", "bin", "-DBARE_METAL", "-DBARE_PRETOK", "-DFAST_Q8=1", "-DAVX1=0",
                *(["-DBIOS_Q4_PAIR"] if tuned and name in ("transformer", "matmul_sse2") else []),
                *(["-DQ4_SSSE3"] if tuned and name == "matmul_sse2" else []),
                "-DSSE2=1", "-Dalignb=reserve_align", "-I../../shared/", SHARED / (name + ".asm")], text=True)
            for line in lines.splitlines():
                if line.startswith(("[global ", "[extern ")):
                    continue
                print(line.replace("[section .rodata]", "[section .text]"), file=out)
        print("[section .text]", file=out)


def fixture(path):
    """Two layers with the production projection widths and a byte vocabulary."""
    tok = 128
    offsets = 64 + 256*4
    chars = (offsets + (VOCAB+1)*4 + 63) & -64
    table = chars + 256
    embed = tok + table + 16*(1 << 19)
    layers = embed + VOCAB*1088
    norm = layers + 2*STRIDE
    size = norm + 4096
    with path.open("wb") as f:
        f.write(struct.pack("<10I2f4I8Q", 0x4c4d5341, 2, 1024, 3072, 2, 16, 8, 128,
                            VOCAB, CONTEXT, 1e-6, 1e6, 151643, 151645, 0x7ffff, 7,
                            tok, embed, layers, STRIDE, norm, size, 0, 0))
        f.write(struct.pack("<4Q", 64, offsets, chars, table))
        f.seek(tok + 64)
        f.write(struct.pack("<256I", *range(256)))
        f.write(struct.pack("<256I", *range(256)))
        f.write(struct.pack("<I", 256) * (VOCAB + 1 - 256))
        f.seek(tok + chars)
        f.write(bytes(range(256)))
        f.write(b"\xff" * (16 << 19))
        # The final chat prefix and printable tokens share a positive embedding.
        f.seek(embed)
        block = (b"\x01"*1024 + struct.pack("<e", 1/64)*32) * 128
        for _ in range(VOCAB//128):
            f.write(block)
        f.seek(embed + 65*1088)
        f.write(b"\x02"*1024)
        f.seek(layers)
        for layer in range(2):
            f.write(struct.pack("<f", 1.0)*2304)
            for rows, width in ((4096, 1024), (1024, 2048), (6144, 1024), (1024, 3072)):
                # Scales and signed weights vary across blocks, rows and layers.
                scales = struct.pack("<4e", 1/4096, 1/8192, 1/4096, 1/2048) * (width//128)
                for row in range(rows):
                    pattern = bytes([1, 255, 1 + row%3, 1 + layer])
                    f.write(pattern*(width//4) + scales)
        assert f.tell() == norm
        f.write(struct.pack("<f", 1.0)*1024)


def validate(model, demo):
    size = model.stat().st_size
    with model.open("rb") as f:
        header = f.read(128)
        h = struct.unpack("<10I2f4I8Q", header)
    dim, hidden, layers, heads = h[2:6]
    profile = (dim, hidden, layers, heads)
    q4 = h[1] == 4
    allowed = {(1024, 3072, 2, 16)} if demo else PROFILES
    if profile not in allowed:
        raise ValueError("unsupported Qwen3 geometry")
    if (demo and q4) or (dim == 2560 and not q4):
        raise ValueError("unsupported precision for this profile")
    row = 9 if q4 else 17
    query = heads * 128
    stride = 4*(2*dim + 256) + dim*(2*query + 2048 + 3*hidden)*row//16
    if (h[:2] != (0x4c4d5341, 4 if q4 else 2) or h[6:9] != (8, 128, VOCAB)
            or not 0 < h[9] <= NATIVE_CONTEXT or h[14:16] != (0x7ffff, 31 if q4 else 7)
            or h[19] != stride or h[21] != size or size > (2816 << 20)
            or h[22:] != (0, 127 if q4 else 0)
            or any(i % 64 for i in h[16:21]) or h[16] < 128 or h[17] <= h[16]
            or h[18] != h[17] + VOCAB*dim*row//16 or h[20] != h[18] + layers*stride
            or h[20] + dim*4 != size):
        raise ValueError("expected tied Qwen3 ASML with uniform Q8_0 v2 or Q4_0 v4 and FP16 scales")
    return size, header


def cache_window(header, mode=None):
    """Return the physical VRAM allocation bounds for the selected build."""
    embed = struct.unpack_from("<Q", header, 72)[0]
    norm = struct.unpack_from("<Q", header, 96)[0]
    if mode != "full-vram" or norm - embed <= (384 << 20):
        return 64 << 20, 448 << 20
    return 512 << 20, 1 << 32


def main():
    parser = argparse.ArgumentParser()
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument("--model", type=Path)
    choice.add_argument("--demo", action="store_true")
    parser.add_argument("--check-only", action="store_true", help="assemble and check the boot layout without writing an image")
    parser.add_argument("--recovery", action="store_true")
    cache = parser.add_mutually_exclusive_group()
    cache.add_argument("--tuned", dest="mode", action="store_const", const="tuned",
                       help="time verified GPU projections and available CPU kernels for Q4_0")
    cache.add_argument("--auto", dest="mode", action="store_const", const="auto",
                       help="time direct host GPU reads and SSE2 at boot and select the faster backend")
    cache.add_argument("--low-vram", dest="mode", action="store_const", const="low-vram",
                       help="use the default 384 MiB cache with a separate output filename")
    cache.add_argument("--full-vram", dest="mode", action="store_const", const="full-vram",
                       help="attempt a larger cache above 512 MiB for hardware diagnostics")
    cache.add_argument("--stage-only", dest="mode", action="store_const", const="staged",
                       help="run GPU projections from the coherent arena without a model cache")
    parser.add_argument("--net", action="store_true")
    parser.add_argument("--context", type=int, help="override the bios.inc context for machines without RAM above 4 GiB")
    parser.add_argument("--ip", default="192.168.1.81")
    parser.add_argument("--gw", default="192.168.1.1")
    parser.add_argument("--port", type=int, help="HTTP TCP port for --net (default 80)")
    parser.add_argument("--token", help="fixed 32 character API token for --net, defaults to NET_TOKEN or a private generated token for T5500 builds")
    args = parser.parse_args()
    if args.recovery and args.demo:
        parser.error("--recovery requires --model")
    if args.mode == "tuned" and args.demo:
        parser.error("--tuned requires a Q4_0 model")
    if args.mode == "auto" and args.demo:
        parser.error("--auto requires --model")
    BUILD.mkdir(parents=True, exist_ok=True)
    context = args.context or (1024 if args.demo else CONTEXT)
    model = args.model or BUILD / "fixture.asmbin"
    if args.demo:
        fixture(model)
    try:
        size, header = validate(model, args.demo)
    except (OSError, ValueError, struct.error) as error:
        parser.error(str(error))
    header = bytearray(header)
    version, dim, hidden, layers, heads = struct.unpack_from("<5I", header, 4)
    if args.mode == "tuned" and version != 4:
        parser.error("--tuned requires a Q4_0 model")
    widths = sorted({dim, heads*128, hidden})
    quant = "q4" if version == 4 else "q8"
    subprocess.run([sys.executable, "../kernels/sm61/q8.py", BUILD / "projections.inc",
                    quant, *map(str, widths)], check=True)
    if context > NATIVE_CONTEXT:
        parser.error(f"--context is limited to {NATIVE_CONTEXT}")
    struct.pack_into("<I", header, 36, max(struct.unpack_from("<I", header, 36)[0], context))
    (BUILD / "header.bin").write_bytes(header)
    shared_code(args.mode == "tuned")
    model_sectors = (size+511)//512
    sectors = MODEL_LBA + model_sectors
    if args.recovery:
        mirror = (sectors + 2047) & -2048
        sectors = mirror + model_sectors
        crc = zlib.crc32(header)
        with model.open("rb") as src:
            src.seek(128)
            for chunk in iter(lambda: src.read(1 << 20), b""):
                crc = zlib.crc32(chunk, crc)
    flags = ["nasm", "-Wall", "-Werror", "-DBOOT_BIOS", "-DGPU_TARGET_GP10X",
             "-DNO_GSP_BLOBS", "-I.", "-I../../shared/", "-f", "bin",
             f"-DQWEN_BYTES={size}", f"-DQWEN_LBA={MODEL_LBA}", f"-DBIOS_IMG_SECTORS={sectors}"]
    # The sector-rounded model at 64 MiB is followed by at least 64 MiB of heap.
    limit = max(1 << 30, (128 << 20) + model_sectors*512)
    profile = PROFILES.get((dim, hidden, layers, heads), "demo")
    title = f"Qwen3 {profile}  /  {quant.upper()}_0  /  {layers} layers"
    if args.mode in ("staged", "tuned", "auto"):
        title += f"  /  {args.mode.upper()}"
    if args.mode == "tuned":
        flags.extend(["-DQWEN_AUTO", "-DQWEN_TUNED", "-DBIOS_Q4_PAIR", "-DQWEN_CACHE"])
    elif args.mode == "auto":
        flags.extend(["-DQWEN_AUTO", "-DQWEN_DIRECT"])
    elif args.mode == "staged":
        flags.append("-DQWEN_STAGE_ONLY")
    else:
        flags.append("-DQWEN_CACHE")
    base, end = cache_window(header, args.mode)
    flags.extend([f"-DQWEN_LIMIT={limit}", f"-DQWEN_TITLE='{title}'",
                  f"-DQWEN_K0={widths[0]}", f"-DQWEN_K1={widths[1]}",
                  f"-DQWEN_K2={widths[-1]}"])
    flags.extend([f"-DGP10X_ALLOC_BASE={base}", f"-DGP10X_ALLOC_END={end}"])
    if version == 4:
        flags.append("-DQWEN_Q4")
    if args.demo:
        flags.append("-DQWEN_DEMO")
    if args.context or args.demo:
        flags.append(f"-DQWEN_CONTEXT={context}")
    token = (args.token or os.environ.get("NET_TOKEN", "")) if args.net else ""
    if token and not re.fullmatch(r"[A-Za-z0-9._-]{32}", token):
        parser.error("the token requires exactly 32 characters from A-Z a-z 0-9 . _ -")
    t5500 = args.recovery and args.mode == "tuned" and profile == "4B"
    if args.net:
        flags.append(f"-DBIOS_MODEL_NAME='qwen3-{profile.lower()}'")
        octets = [int(part) for part in args.ip.split(".")]
        if len(octets) != 4 or any(not 0 <= part <= 255 for part in octets):
            parser.error("--ip requires a dotted IPv4 address")
        gw = [int(part) for part in args.gw.split(".")]
        if len(gw) != 4 or any(not 0 <= part <= 255 for part in gw):
            parser.error("--gw requires a dotted IPv4 address")
        port = 80 if args.port is None else args.port
        if not 1 <= port <= 65535:
            parser.error("--port requires 1..65535")
        if t5500 and not token and not args.check_only:
            try:
                token = t5500_token(BUILD / "t5500.token")
            except (ValueError, OSError):
                parser.error("A private t5500.token file with 32 lowercase hex digits is required. Check ownership and mode 0600.")
            print("API token file:", BUILD / "t5500.token")
        if token:
            flags.append("-DBIOS_NET_TOKEN")
        flags.extend([f"-DBIOS_NET_PORT={port}", "-DBIOS_NET", "-DBIOS_ETHERNET_DIAGNOSTICS", f"-DBIOS_NET_IP=0x{int.from_bytes(bytes(octets), 'big'):08X}",
                      f"-DBIOS_NET_GW=0x{int.from_bytes(bytes(gw), 'big'):08X}"])
    if args.recovery:
        flags.extend([f"-DQWEN_MIRROR={mirror}", f"-DQWEN_CRC={crc}"])
    for warning in ("reloc-abs-word", "reloc-abs-dword", "reloc-abs-qword", "reloc-rel-dword"):
        arg = "-w-" + warning
        (BUILD / "probe.asm").write_text("nop\n")
        probe = subprocess.run(["nasm", "-Wall", "-Werror", arg, "-f", "bin", "-o", BUILD/"probe", BUILD/"probe.asm"],
                               capture_output=True)
        if not probe.returncode and b"unknown warning" not in probe.stderr:
            flags.append(arg)
    boot = bytearray()
    for name in ("stage1", "stage2", "payload"):
        dest = BUILD / (name + ".bin")
        subprocess.run([*flags, f"bios/{name}.asm", "-o", dest], check=True)
        boot.extend(dest.read_bytes())
    if token:
        # Only the final image contains the credential.
        marker = b"QWEN_API_TOKEN_SLOT"
        if boot.count(marker + bytes(33)) != 1:
            raise ValueError("Invalid BIOS token slot")
        start = boot.index(marker + bytes(33)) + len(marker)
        boot[start:start+32] = token.encode("ascii")
    payload_offset = 17 * 512
    if (len(boot) > MODEL_LBA*512 or boot[510:512] != b"\x55\xaa"
            or struct.unpack_from("<II", boot, 454) != (1, sectors-1)
            or struct.unpack_from("<I", boot, payload_offset)[0]*512 != len(boot)-payload_offset):
        raise ValueError("invalid BIOS layout")
    if args.check_only:
        print(title, "boot bytes", len(boot), "required low RAM end", hex(limit))
        return
    image = BUILD / ("diagnostic.img" if args.demo else "qwen3.img")
    if args.recovery:
        image = BUILD / "qwen3-recovery.img"
    if args.net:
        image = image.with_name(image.stem.replace("qwen3", "qwen3-net") + image.suffix)
    if t5500:
        image = BUILD / "t5500.img"
    elif args.mode:
        image = image.with_name(f"{image.stem}-{args.mode}.img")
    tmp = image.with_suffix(".tmp")
    tmp.unlink(missing_ok=True)
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600 if token else 0o666)
    with os.fdopen(fd, "wb") as out, model.open("rb") as src:
        out.write(boot)
        for lba in ([MODEL_LBA, mirror] if args.recovery else [MODEL_LBA]):
            out.seek(lba*512)
            src.seek(0)
            shutil.copyfileobj(src, out, 1 << 20)
            if out.tell() != lba*512 + size:
                raise ValueError("model size changed during build")
            out.seek(lba*512)
            out.write(header)
            out.seek(lba*512 + size)
        out.truncate(sectors*512)
    tmp.replace(image)
    print(image, sectors*512, "bytes")


if __name__ == "__main__":
    main()
