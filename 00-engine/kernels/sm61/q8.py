"""Generate Pascal GEMV code for the row split Q8_0 layout of ASML v2."""

import struct
import sys
from pathlib import Path

from transformer import Kernel

WIDTHS = (1024, 2048, 3072)


def projection(width):
    if width not in WIDTHS:
        raise ValueError("unsupported Q8 projection width")
    k = Kernel(workspace=False)
    # R0 is the lane and R1 is the output row within the launch.
    k.emit(0xf0c8000002170000, True)
    k.emit(0xf0c8000002570001, True)
    k.emit(0x4c18010005270004)
    k.emit(0x4c98078005370005)
    k.emit(0x4c1801000547010c)
    k.emit(0x4c9807800557000d)
    # The stride is K + K/16 bytes, with all weights below the first VRAM 4 GiB.
    k.emit(0x4c98078005070002)
    k.emit(0x4c98078005170003)
    for bit in range(12):
        if (width + width//16) & (1 << bit):
            k.emit(0x5c18000000270102 | bit << 39)
    k.emit(0x5c10000000070206)
    k.emit(0x4c98078005170007)
    acc = 255
    for block in range(width//32):
        k.emit(0xeed1200000070608 | (block*32) << 20, True)
        k.emit(0x5cb8000000872a08, True)
        k.emit(0xeed2200000070209 | (width + block*2) << 20, True)
        k.emit(0x5ca8000000970609, True)
        k.mul(8, 8, 9)
        k.emit(0xeed420000007040b | (block*128) << 20, True)
        k.emit(0x5980000000b7080a | acc << 39)
        acc = 10
    for mask in (1, 2, 4, 8, 16):
        k.emit(0xef170000f0070a0f | 31 << 34 | mask << 20, True)
        k.add(10, 10, 15)
    # Only lane zero is allowed to store the warp sum.
    k.emit(0x5b6403800ff70007)
    k.emit(0xeedc200000000c0a)
    return k.pack()


if __name__ == "__main__":
    with Path(sys.argv[1]).open("w") as out:
        for width in WIDTHS:
            code = projection(width)
            out.write(f"align 8,db 0\nq8_{width}:\n")
            for group in struct.iter_unpack("<4Q", code):
                out.write("    dq " + ",".join(map(hex, group)) + "\n")
            out.write(f"q8_{width}_end:\n")
