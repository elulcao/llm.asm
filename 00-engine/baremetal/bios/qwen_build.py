"""Assemble the shared SSE2 modules into the flat BIOS address space."""

import argparse
import shutil
import struct
import subprocess
import zlib
from pathlib import Path

BUILD = Path("build/qwen")
SHARED = Path("../../shared")
MODEL_LBA = 2048
MAX_BYTES = 768 << 20
VOCAB = 151936
STRIDE = 4*(1024*2 + 128*2) + (4096+6144)*1088 + 1024*(2176+3264)


def shared_code():
    with (BUILD / "shared.inc").open("w") as out:
        for name in ("math", "matmul_sse2", "pretok", "tokenizer", "transformer"):
            lines = subprocess.check_output([
                "nasm", "-E", "-f", "bin", "-DBARE_METAL", "-DBARE_PRETOK", "-DFAST_Q8=1", "-DAVX1=0",
                "-DSSE2=1", "-I../../shared/", SHARED / (name + ".asm")], text=True)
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
                            VOCAB, 512, 1e-6, 1e6, 151643, 151645, 0x7ffff, 7,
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
        h = struct.unpack("<10I2f4I8Q", f.read(128))
    if (h[:9] != (0x4c4d5341, 2, 1024, 3072, 2 if demo else 28, 16, 8, 128, VOCAB)
            or h[9] < 512 or h[14:16] != (0x7ffff, 7) or h[19] != STRIDE
            or h[21] != size or size > MAX_BYTES or h[22] or h[23]
            or any(i % 64 for i in h[16:21]) or h[16] < 128 or h[17] <= h[16]
            or h[18] != h[17] + VOCAB*1088 or h[20] != h[18] + h[4]*STRIDE
            or h[20] + 4096 != size):
        raise ValueError("expected tied Qwen3 0.6B ASML v2 Q8_0 with FP16 scales")
    return size


def main():
    parser = argparse.ArgumentParser()
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument("--model", type=Path)
    choice.add_argument("--demo", action="store_true")
    parser.add_argument("--recovery", action="store_true")
    args = parser.parse_args()
    if args.recovery and args.demo:
        parser.error("--recovery requires --model")
    BUILD.mkdir(parents=True, exist_ok=True)
    model = args.model or BUILD / "fixture.asmbin"
    if args.demo:
        fixture(model)
    try:
        size = validate(model, args.demo)
    except (OSError, ValueError, struct.error) as error:
        parser.error(str(error))
    with model.open("rb") as src:
        (BUILD / "header.bin").write_bytes(src.read(128))
    shared_code()
    model_sectors = (size+511)//512
    sectors = MODEL_LBA + model_sectors
    if args.recovery:
        mirror = (sectors + 2047) & -2048
        sectors = mirror + model_sectors
        crc = 0
        with model.open("rb") as src:
            for chunk in iter(lambda: src.read(1 << 20), b""):
                crc = zlib.crc32(chunk, crc)
    flags = ["nasm", "-Wall", "-Werror", "-DBOOT_BIOS", "-DGPU_TARGET_GP10X",
             "-DNO_GSP_BLOBS", "-I.", "-I../../shared/", "-f", "bin",
             f"-DQWEN_BYTES={size}", f"-DQWEN_LBA={MODEL_LBA}", f"-DBIOS_IMG_SECTORS={sectors}"]
    if args.demo:
        flags.append("-DQWEN_DEMO")
    if args.recovery:
        flags.extend([f"-DQWEN_MIRROR={mirror}", f"-DQWEN_CRC={crc}"])
    for warning in ("reloc-abs-word", "reloc-abs-dword", "reloc-abs-qword", "reloc-rel-dword"):
        arg = "-w-" + warning
        probe = subprocess.run(["nasm", "-Werror", arg, "-f", "bin", "-o", BUILD/"probe", "/dev/null"],
                               stderr=subprocess.DEVNULL)
        if not probe.returncode:
            flags.append(arg)
    boot = bytearray()
    for name in ("stage1", "stage2", "payload"):
        dest = BUILD / (name + ".bin")
        subprocess.run([*flags, f"bios/{name}.asm", "-o", dest], check=True)
        boot.extend(dest.read_bytes())
    payload_offset = 17 * 512
    if (len(boot) > MODEL_LBA*512 or boot[510:512] != b"\x55\xaa"
            or struct.unpack_from("<II", boot, 454) != (1, sectors-1)
            or struct.unpack_from("<I", boot, payload_offset)[0]*512 != len(boot)-payload_offset):
        raise ValueError("invalid BIOS layout")
    image = BUILD / ("diagnostic.img" if args.demo else "qwen3.img")
    if args.recovery:
        image = BUILD / "qwen3-recovery.img"
    tmp = image.with_suffix(".tmp")
    with tmp.open("wb") as out, model.open("rb") as src:
        out.write(boot)
        for lba in ([MODEL_LBA, mirror] if args.recovery else [MODEL_LBA]):
            out.seek(lba*512)
            src.seek(0)
            shutil.copyfileobj(src, out, 1 << 20)
            if out.tell() != lba*512 + size:
                raise ValueError("model size changed during build")
        out.truncate(sectors*512)
    tmp.replace(image)
    print(image, sectors*512, "bytes")


if __name__ == "__main__":
    main()
