"""Check Pascal Q8_0 and Q4_0 projections against independent scalar dot products."""

import random
import struct
import unittest

from q8 import Q4_WIDTHS, WIDTHS, projection
from test_transformer import fp32


def run_row(code, row, packed, x, weights_base):
    registers = [[None]*16 + [None]*239 + [0] for _ in range(32)]
    cbuf = [weights_base & 0xffffffff, weights_base >> 32, 0x123000, 0, 0x133000, 0, 0xfffffff8]
    stores = []
    pending = False
    exited = False
    for ctrl, *ops in struct.iter_unpack("<4Q", code):
        for i, op in enumerate(ops):
            timing = ctrl >> (21*i) & 0x1fffff
            assert timing >> 11 & 63 == int(pending)
            prefix = op >> 48
            pending = prefix in (0xf0c8, 0xeed1, 0xeed2, 0xeed4, 0x5cb8, 0x5ca8, 0xef17)
            assert timing & 0x7ff == (0x71f if pending else 0x7ff)
            if op == 0x50b0000000070f00:
                continue
            assert not exited
            if op == 0xe30000000007000f:
                exited = True
                continue
            dst, src, rhs = op & 255, op >> 8 & 255, op >> 20 & 255
            imm, shift = op >> 20 & 0xffffff, op >> 39 & 31
            assert op >> 16 & 15 == (0 if prefix == 0xeedc else 7)
            for lane, r in enumerate(registers):
                if prefix == 0xf0c8:
                    r[dst] = {33: lane, 37: row}[imm]
                elif prefix in (0x4c18, 0x4c98):
                    value = cbuf[(imm & 0x3fff)-80]
                    r[dst] = value + ((r[src] << shift) if prefix == 0x4c18 else 0)
                elif prefix in (0x5c18, 0x5c10):
                    r[dst] = (r[src] << shift) + r[rhs]
                elif prefix in (0xeed1, 0xeed2):
                    start = weights_base + row*len(packed)
                    offset = (r[src+1] << 32) + (r[src] & 0xffffffff) + imm - start
                    assert 0 <= offset < len(packed)
                    fmt = "<b" if prefix == 0xeed1 else "<H"
                    r[dst] = struct.unpack_from(fmt, packed, offset)[0]
                elif prefix == 0x3847:
                    assert imm == 15
                    r[dst] = r[src] & imm
                elif prefix == 0x3828:
                    assert imm == 4
                    r[dst] = (r[src] & 0xffffffff) >> imm
                elif prefix == 0x4c10:
                    assert (imm & 0x3fff) == 0x56
                    r[dst] = (r[src] + cbuf[6]) & 0xffffffff
                    r[dst] -= 1 << 32 if r[dst] >> 31 else 0
                elif prefix == 0xeed4:
                    index = r[src] + imm - cbuf[2]
                    assert index >= 0 and index % 4 == 0 and r[src+1] == 0
                    r[dst] = x[index//4]
                elif prefix == 0x5ca8:
                    assert src == 6
                    r[dst] = struct.unpack("<e", struct.pack("<H", r[rhs]))[0]
                elif prefix == 0x5cb8:
                    assert src == 0x2a
                    r[dst] = float(r[rhs])
                elif prefix == 0x5c68:
                    r[dst] = fp32(r[src]*r[rhs])
                elif prefix == 0x5980:
                    r[dst] = fp32(r[src]*r[rhs] + r[op >> 39 & 255])
                elif prefix == 0xef17:
                    assert op >> 34 & 0x1fff == 31 and op >> 28 & 15 == 15 and src != dst
                    r[dst] = registers[lane ^ (rhs & 31)][src]
                elif prefix == 0x5c58:
                    r[dst] = fp32(r[src]+r[rhs])
                elif prefix == 0x5b64:
                    assert op == 0x5b6403800ff70007
                    r[16] = r[src] == r[rhs]
                elif prefix == 0xeedc:
                    if r[16]:
                        assert r[src] + imm == cbuf[4] + row*4 and r[src+1] == 0
                        stores.append(r[dst])
                else:
                    raise AssertionError(hex(op))
    assert exited and not pending and len(stores) == 1
    return stores[0]


class ProjectionTest(unittest.TestCase):
    def test_row_split(self):
        rng = random.Random(106)
        for k in WIDTHS:
            for row in (0, 1, 128*3264//(k*17//16)-1, 1023, 6143, 16383):
                with self.subTest(k=k, row=row):
                    weights = [rng.randint(-127, 127) for _ in range(k)]
                    x = [fp32(rng.uniform(-1, 1)) for _ in range(k)]
                    scales = [2.0**(-7 - i%8) for i in range(k//32)]
                    scales[:3] = [0, 2**-20, 0.125]
                    packed = struct.pack(f"<{k}b{k//32}e", *weights, *scales)
                    expected = sum(a*b*scales[i//32] for i, (a, b) in enumerate(zip(weights, x)))
                    for base in (0x8004000000, 0x00241000):
                        with self.subTest(base=hex(base)):
                            actual = run_row(projection(k), row, packed, x, base)
                            self.assertAlmostEqual(actual, expected, delta=0.0002*(1+abs(expected)))

    def test_packed_q4(self):
        rng = random.Random(461)
        for k in Q4_WIDTHS:
            code = projection(k, q4=True)
            weights = [rng.randrange(-8, 8) for _ in range(k)]
            scales = [(-1)**i * 2.0**(-4-i%7) for i in range(k//32)]
            x = [fp32(rng.uniform(-1, 1)) for _ in range(k)]
            packed = bytes((weights[i]+8) | ((weights[i+32]+8) << 4)
                           for i in range(k) if i % 64 < 32)
            packed += struct.pack(f"<{len(scales)}e", *scales)
            expected = sum(a*b*scales[i//32] for i, (a, b) in enumerate(zip(weights, x)))
            for base, row in ((0x241000, 1), (0x8081000000, 6143), (0x80000fc0, 6143),
                              (0x4000000000, 0), (0x407fffffc0, 6143)):
                with self.subTest(k=k, base=base):
                    actual = run_row(code, row, packed, x, base)
                    self.assertAlmostEqual(actual, expected, delta=0.0002*(1+abs(expected)))

    def test_invalid_width(self):
        with self.assertRaises(ValueError):
            projection(1536)


if __name__ == "__main__":
    unittest.main()
