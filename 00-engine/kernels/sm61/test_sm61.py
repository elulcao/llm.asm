"""Functional checks for the fixed SM61 launch shapes, without GPU timing simulation."""

import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def assemble(name):
    nasm = sys.argv[1] if len(sys.argv) > 1 else "nasm"
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "kernel.asm"
        binary = source.with_suffix(".bin")
        source.write_text(f'%include "sass_sm61.inc"\nS61_{name}\n')
        subprocess.run([nasm, "-Werror", "-f", "bin", "-o", binary, source], check=True)
        return binary.read_bytes()


def execute(code, a, b):
    memory = dict(enumerate(a + b))
    constants = [0, 0, 1024, 0, 2048, 0]
    for block in range(4):
        registers = [[0] * 16 + [None] * 239 + [0] for _ in range(64)]
        shared = {}
        pending = {}
        barriers = 0
        exited = False
        for control, *ops in struct.iter_unpack("<4Q", code):
            if ops[0] >> 48 in (0xf0c8, 0xeed4, 0xef4c, 0xef5c):
                field = 8 if ops[0] >> 48 == 0xef5c else 5
                assert (control >> field) & 7 == 0
                assert (control >> (21 + field)) & 7 == 1
                assert (control >> (42 + 11)) & 3 == 3
            for op in ops:
                if op == 0x50b0000000070f00:
                    continue
                assert not exited
                if op == 0xe30000000007000f:
                    exited = True
                    continue
                if op == 0xf0a81b8000070000:
                    if barriers % 2 == 0:
                        assert set(pending) == set(range(0, 512, 4))
                        shared, pending = pending, {}
                    else:
                        shared.clear()
                    barriers += 1
                    continue
                dst, src = op & 255, op >> 8 & 255
                imm, shift = op >> 20 & 0xffffff, op >> 39 & 31
                prefix = op >> 48
                assert dst < 16
                for tid, r in enumerate(registers):
                    if prefix == 0xf0c8:
                        r[dst] = {0x21: tid, 0x25: block}[imm]
                    elif prefix == 0x3828:
                        r[dst] = r[src] >> imm
                    elif prefix == 0x3847:
                        r[dst] = r[src] & imm
                    elif prefix == 0x5c18:
                        r[dst] = (r[src] << shift) + r[imm & 255]
                    elif prefix == 0x4c18:
                        r[dst] = (r[src] << shift) + constants[(imm & 0x3fff) - 80]
                    elif prefix == 0x4c98:
                        r[dst] = constants[(imm & 0x3fff) - 80]
                    elif prefix in (0xeed4, 0xeedc):
                        address = r[src] + imm
                        assert r[src + 1] == 0 and address % 4 == 0
                        index = address // 4
                        if prefix == 0xeed4:
                            assert 0 <= index < 512
                            r[dst] = memory[index]
                        else:
                            assert 512 <= index < 768 and index not in memory
                            memory[index] = r[dst]
                    elif prefix == 0xef5c:
                        address = r[src] + imm
                        assert not shared and address not in pending
                        pending[address] = r[dst]
                    elif prefix == 0xef4c:
                        r[dst] = shared[r[src] + imm]
                    elif prefix == 0x5980:
                        r[dst] = r[src] * r[imm & 255] + r[op >> 39 & 255]
                    elif prefix == 0x5c58:
                        r[dst] = r[src] + r[imm & 255]
                    elif prefix == 0x5c68:
                        r[dst] = r[src] * r[imm & 255]
                    else:
                        raise AssertionError(hex(op))
        assert exited and not pending
        assert barriers == (3 if shared else 0)
    return [memory[i] for i in range(512, 768)]


def check(emit):
    rng = random.Random(61)
    a, b = ([rng.randrange(-128, 128) / 8 for _ in range(256)] for _ in range(2))
    product = [sum(a[row * 16 + k] * b[k * 16 + col] for k in range(16))
               for row in range(16) for col in range(16)]
    for name, expected in [
        ("MATMUL_TILED_F32", product),
        ("RESIDUAL_F32", [x + y for x, y in zip(a, b)]),
        ("GATE_F32", [x * y for x, y in zip(a, b)]),
    ]:
        code = emit(name)
        assert len(code) <= 1024
        assert execute(code, a, b) == expected
        print(f"{name} {len(code)} bytes, 256/256")


if __name__ == "__main__":
    check(assemble)
