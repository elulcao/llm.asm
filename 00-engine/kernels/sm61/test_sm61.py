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


def execute(code, a, b, transfer=None):
    source, target = transfer or (0, 2048)
    memory = {source + 4*i: value for i, value in enumerate(a + b)}
    constants = [0, 0, 1024, 0, 2048, 0]
    if transfer:
        constants += [None] * 2 + [source & 0xffffffff, source >> 32,
                                   target & 0xffffffff, target >> 32]
    assert len(a) % 64 == 0
    for block in range(len(a) // 64):
        registers = [[0] * 16 + [None] * 239 + [0] for _ in range(64)]
        shared = {}
        pending = {}
        barriers = 0
        exited = False
        for control, *ops in struct.iter_unpack("<4Q", code):
            if transfer and ops[0] >> 48 == 0xeed4:
                assert (control >> 5) & 7 == 0
                assert control >> (42 + 11) & 1
            elif ops[0] >> 48 in (0xf0c8, 0xeed4, 0xef4c, 0xef5c):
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
                        assert 0 <= r[src] < 2**32
                        address = (r[src + 1] << 32) + r[src] + imm
                        assert address % 4 == 0
                        if transfer:
                            base = source if prefix == 0xeed4 else target
                            assert address == base + (block * 64 + tid) * 4
                        if prefix == 0xeed4:
                            assert source <= address < source + 4*(len(a) + len(b))
                            r[dst] = memory[address]
                        else:
                            assert target <= address < target + 4*len(a) and address not in memory
                            memory[address] = r[dst]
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
    return [memory[target + 4*i] for i in range(len(a))]


def check(emit):
    rng = random.Random(61)
    a, b = ([rng.randrange(-128, 128) / 8 for _ in range(256)] for _ in range(2))
    copy = emit("COPY_U32")
    words = [rng.getrandbits(32) for _ in range(256)]
    host = 0x3bb800
    for vram in (0x8004000000, 0x801dfffc00, 0x8080000000):
        for pair in ((host, vram), (vram, host)):
            assert execute(copy, words, [], pair) == words
    # The last chunk of the 4B cache is shorter than the 408 KiB arena.
    size = 2_273_276_096 - 9_973_952
    tail = size % (408 * 1024)
    vram = 0x8004000000 + size - tail
    words = [rng.getrandbits(32) for _ in range(tail // 4)]
    assert execute(copy, words, [], (host, vram)) == words
    assert execute(copy, words, [], (vram, host)) == words
    print(f"COPY_U32 {len(copy)} bytes, both directions through the {tail} byte tail")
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
