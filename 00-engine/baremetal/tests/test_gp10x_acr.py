"""Check the GP106 WPR emitted by the driver against the installed firmware."""

import struct
import subprocess
import sys
from pathlib import Path


def check_wpr(root, output):
    if (root / "nvidia").is_dir():
        root = root / "nvidia"
    shadow, = struct.unpack_from("<Q", output)
    wpr = output[8:]
    assert len(wpr) == 0x40000
    start = shadow + len(wpr)
    assert start == 0x17FDC0000 and start % 0x40000 == 0
    assert 0x18000000 <= start < start + len(wpr) <= 6 << 30
    cursor = 0x300
    for i, (falcon, sig_path) in enumerate((
        (2, "gp106/gr/fecs_sig.bin"),
        (3, "gp106/gr/gpccs_sig.bin"),
        (7, "gp102/sec2/sig.bin"),
    )):
        sig = (root / sig_path).read_bytes()
        version, = struct.unpack_from("<I", sig, 80)
        ident, lsb, owner, lazy, ver, status = struct.unpack_from("<6I", wpr, i * 24)
        assert (ident, owner, lazy, ver, status) == (falcon, 7, falcon != 7, version, 1)
        assert lsb == cursor, f"Falcon {falcon} LSB at {lsb:#x}, expected {cursor:#x}"
        assert wpr[lsb:lsb + 192] == sig
        fields = struct.unpack_from("<12I", wpr, lsb + 192)
        image, code, data, bl, imem, bld, size, *app = fields
        assert image == (lsb + 256 + 4095) & ~4095
        assert bld == image + code + data
        assert size == 256 and bld + size <= len(wpr)
        cursor = bld + size
        if falcon != 7:
            name = "fecs" if falcon == 2 else "gpccs"
            inst = (root / f"gp102/gr/{name}_inst.bin").read_bytes()
            payload = (root / f"gp106/gr/{name}_data.bin").read_bytes()
            assert app == [bl, (len(inst) + 255) & ~255, code, (len(payload) + 255) & ~255,
                           8 if falcon == 3 else 0]
            assert wpr[image + bl:image + bl + len(inst)] == inst
            assert wpr[image + code:image + code + len(payload)] == payload
            continue
        sec = root / "gp102/sec2"
        desc = struct.unpack_from("<33I", (sec / "desc.bin").read_bytes())
        payload = (sec / "image.bin").read_bytes()
        assert wpr[image:image + len(payload)] == payload
        assert (bl, imem) == ((desc[21] + 255) & ~255, desc[22])
        assert app == [desc[24] + desc[29], desc[30], desc[24] + desc[31], desc[32], 0]
        base = start + image + desc[24]
        assert struct.unpack_from("<IIQIIIQIQII", wpr, bld) == (
            0, 6, base, desc[25], desc[30], desc[27], base + desc[31], desc[32],
            base, 1, 0x01000000)
    assert struct.unpack_from("<I", wpr, 72)[0] == 0xffffffff


if __name__ == "__main__":
    check_wpr(Path(sys.argv[1]), subprocess.check_output([sys.argv[2]]))
    print("GP106 WPR and SEC2 port checks passed")
