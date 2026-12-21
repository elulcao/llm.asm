"""Decode the packed BIOS image and execute each SM61 instruction across eight lanes."""

import math
import struct
import unittest

from transformer import BIOS_SEED, Decoder


def fp32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def run_kernel(code, data, output):
    regs = [[None] * 16 for _ in range(8)]
    writes = set()
    pending = False
    exited = False
    for control, *instructions in struct.iter_unpack("<4Q", code):
        for slot, op in enumerate(instructions):
            timing = control >> (slot * 21) & 0x1fffff
            assert (timing >> 11 & 63) == int(pending)
            prefix = op >> 48
            pending = prefix in (0xf0c8, 0xeed1, 0xeed4, 0x5cb8, 0x5080, 0xef17)
            assert timing & 0x7ff == (0x71f if pending else 0x7ff)
            if op == 0x50b0000000070f00:
                continue
            assert not exited
            if op == 0xe30000000007000f:
                exited = True
                continue
            dst, src, rhs = op & 255, op >> 8 & 255, op >> 20 & 255
            offset = op >> 20 & 0xffffff
            assert op >> 16 & 15 == 7
            for lane, r in enumerate(regs):
                if op == 0xf0c8000002170000:
                    r[dst] = lane
                elif prefix == 0x4c18:
                    assert offset & 0x3fff == 80
                    r[dst] = r[src] << (op >> 39 & 31)
                elif prefix == 0x4c98:
                    assert offset & 0x3fff in (80, 81)
                    r[dst] = 0
                elif prefix in (0xeed1, 0xeed4, 0xeedc):
                    address = r[src] + offset
                    assert r[src + 1] == 0 and op >> 45 & 1
                    if prefix == 0xeedc:
                        assert address == output + 4*lane and address not in writes
                        writes.add(address)
                        struct.pack_into("<f", data, address, r[dst])
                    else:
                        fmt = "<b" if prefix == 0xeed1 else "<f"
                        r[dst] = struct.unpack_from(fmt, data, address)[0]
                elif prefix == 0x5cb8:
                    assert src == 0x2a
                    r[dst] = float(r[rhs])
                elif op >> 55 == 0x5980000000000000 >> 55:
                    acc = op >> 39 & 255
                    r[dst] = fp32(r[src]*r[rhs] + (0 if acc == 255 else r[acc]))
                elif prefix == 0xef17:
                    assert op >> 28 & 15 == 15 and op >> 34 & 0x1fff == 7
                    assert dst != src
                    r[dst] = regs[lane ^ (rhs & 31)][src]
                elif prefix == 0x5c60:
                    assert op >> 39 & 15 == 15
                    r[dst] = max(r[src], r[rhs])
                elif prefix == 0x5c58:
                    sign = -1 if op >> 45 & 1 else 1
                    r[dst] = fp32(r[src] + sign*r[rhs])
                elif prefix == 0x5c68:
                    r[dst] = fp32(r[src]*r[rhs])
                elif prefix == 0x5c90:
                    assert op == (0x5c90008000070000 | rhs << 20 | dst)
                    # The reduced operand is tagged without approximating its internal bit layout.
                    r[dst] = ("EX2", r[rhs])
                elif prefix == 0x5080 and rhs == 2:
                    assert isinstance(r[src], tuple) and r[src][0] == "EX2", "missing RRO.EX2"
                    r[dst] = fp32(2**r[src][1])
                elif prefix == 0x5080:
                    func = {4: lambda x: 1/x, 5: lambda x: 1/math.sqrt(x)}
                    r[dst] = fp32(func[rhs](r[src]))
                else:
                    raise AssertionError(hex(op))
    assert exited and len(writes) == 8 and not pending


class DecoderTest(unittest.TestCase):
    def validate(self, blob):
        size, count, token = struct.unpack_from("<III", blob)
        self.assertEqual(count, 22)
        pos = 12 + size
        data = blob[12:pos]
        for _ in range(count):
            name, length, offset, *reference = struct.unpack_from("<24sII8f", blob, pos)
            self.assertLessEqual(length, 1024)
            self.assertTrue(all(math.isnan(x) for x in struct.unpack_from("<8f", data, offset)))
            pos += 64
            run_kernel(blob[pos:pos+length], data, offset)
            pos += length
            result = struct.unpack_from("<8f", data, offset)
            for actual, expected in zip(result, reference):
                self.assertAlmostEqual(actual, expected, delta=1e-4, msg=name)
        self.assertEqual(pos, len(blob))
        self.assertEqual(max(range(8), key=result.__getitem__), token)
        return token, result

    def test_bios(self):
        blob = Decoder(BIOS_SEED).build()
        self.assertEqual(blob, Decoder(BIOS_SEED).build())
        self.assertEqual(self.validate(blob)[0], 3)
        self.assertEqual(self.validate(Decoder(BIOS_SEED).build((0, 5)))[0], 4)

    def test_context(self):
        for seed in (0, 1, 61, 106):
            with self.subTest(seed=seed):
                first = self.validate(Decoder(seed).build((2, 5)))
                second = self.validate(Decoder(seed).build((0, 5)))
                self.assertNotEqual(first[1], second[1])

    def test_missing_range_reduction(self):
        blob = Decoder(BIOS_SEED).build()
        start = 12 + struct.unpack_from("<I", blob)[0]
        for reg in (10, 11, 9):
            with self.subTest(reg=reg):
                word = struct.pack("<Q", 0x5c90008000070000 | reg << 20 | reg)
                self.assertEqual(blob.count(word, start), 1)
                broken = blob.copy()
                struct.pack_into("<Q", broken, blob.index(word, start), 0x50b0000000070f00)
                with self.assertRaisesRegex(AssertionError, "missing RRO.EX2"):
                    self.validate(broken)

    def test_missing_store(self):
        blob = Decoder(BIOS_SEED).build()
        code = 12 + struct.unpack_from("<I", blob)[0] + 64
        size = struct.unpack_from("<I", blob, code - 40)[0]
        for i in range(code, code + size, 8):
            if struct.unpack_from("<Q", blob, i)[0] >> 48 == 0xeedc:
                struct.pack_into("<Q", blob, i, 0x50b0000000070f00)
        with self.assertRaises(AssertionError):
            self.validate(blob)


if __name__ == "__main__":
    unittest.main()
