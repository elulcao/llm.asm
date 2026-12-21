"""Generate Pascal GEMV code for the row split Q8_0 and Q4_0 layouts of ASML."""

import argparse
import struct
from pathlib import Path

from transformer import Kernel

WIDTHS = (1024, 2048, 3072, 6144)
Q4_WIDTHS = (1024, 2048, 2560, 3072, 4096, 6144, 9728)


def projection(width, q4=False):
    if width not in (Q4_WIDTHS if q4 else WIDTHS):
        raise ValueError("unsupported projection width")
    k = Kernel(workspace=False)
    # R0 is the lane and R1 is the output row within the launch.
    k.emit(0xf0c8000002170000, True)
    k.emit(0xf0c8000002570001, True)
    k.emit(0x4c18010005270004)
    k.emit(0x4c98078005370005)
    k.emit(0x4c1801000547010c)
    k.emit(0x4c9807800557000d)
    codes = width//2 if q4 else width
    stride = codes + width//16
    k.emit(0x4c98078005070002)
    k.emit(0x4c98078005170003)
    for bit in range(stride.bit_length()):
        if stride & (1 << bit):
            k.emit(0x5c18000000270102 | bit << 39)
    k.emit(0x5c10000000070206)
    k.emit(0x4c98078005170007)
    acc = 255
    for block in range(width//32):
        if q4:
            # A packed byte is shared by corresponding lanes of two consecutive blocks.
            if block % 2 == 0:
                k.emit(0xeed120000007060e | (block//2*32) << 20, True)
            # Nibbles use only hardware verified AND, SHR and IADD forms, c[0x158] holds -8.
            if block % 2:
                k.emit(0x3828000000070e08 | 4 << 20)
                k.emit(0x3847000000070808 | 15 << 20)
            else:
                k.emit(0x3847000000070e08 | 15 << 20)
            k.emit(0x4c10000005670808)
        else:
            k.emit(0xeed1200000070608 | (block*32) << 20, True)
        k.emit(0x5cb8000000872a08, True)
        k.emit(0xeed2200000070209 | (codes + block*2) << 20, True)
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
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("quant", nargs="?", choices=("q8", "q4"), default="q8")
    parser.add_argument("widths", nargs="*", type=int)
    args = parser.parse_args()
    q4 = args.quant == "q4"
    with args.output.open("w") as out:
        for width in args.widths or (Q4_WIDTHS if q4 else WIDTHS):
            code = projection(width, q4)
            out.write(f"align 8,db 0\nq8_{width}:\n")
            for group in struct.iter_unpack("<4Q", code):
                out.write("    dq " + ",".join(map(hex, group)) + "\n")
            out.write(f"q8_{width}_end:\n")
