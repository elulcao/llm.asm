"""Build a fixed two token SM61 decoder and its BIOS validation records."""

import math
import random
import struct
import sys
from pathlib import Path

BIOS_SEED = 610
WIDTH = 8
DEFAULT = 0x7ff
WRITE = DEFAULT & ~(7 << 5)
WAIT = DEFAULT | (1 << 11)
NOP = 0x50b0000000070f00
EXIT = 0xe30000000007000f
RECORD = struct.Struct("<24sII8f")
HEADER = struct.Struct("<III")


class Kernel:
    """A single outstanding dependency is tracked per instruction stream."""

    def __init__(self, workspace=True):
        self.ops = []
        self.wait = False
        if not workspace:
            return
        # R2 addresses one FP32 lane, R4 the workspace and R6 one byte lane.
        self.emit(0xf0c8000002170000, True)
        self.emit(0x4c18010005070002)
        self.emit(0x4c98078005170003)
        self.emit(0x4c98078005070004)
        self.emit(0x4c98078005170005)
        self.emit(0x4c18000005070006)
        self.emit(0x4c98078005170007)

    def emit(self, word, variable=False):
        if self.wait and variable:
            self.emit(NOP)
        self.ops.append((WAIT if self.wait else WRITE if variable else DEFAULT, word))
        self.wait = variable

    def load(self, dst, offset, uniform=False):
        base = 4 if uniform else 2
        self.emit(0xeed4200000070000 | offset << 20 | base << 8 | dst, True)

    def binary(self, opcode, dst, left, right):
        self.emit(opcode | right << 20 | left << 8 | dst)

    def mul(self, dst, left, right):
        self.binary(0x5c68000000070000, dst, left, right)

    def add(self, dst, left, right):
        self.binary(0x5c58000000070000, dst, left, right)

    def mufu(self, function, dst, src):
        # Pascal MUFU.EX2 consumes the range reduced operand produced by RRO.EX2.
        if function == 2:
            self.emit(0x5c90008000070000 | src << 20 | dst)
            src = dst
        self.emit(0x5080000000070000 | function << 20 | src << 8 | dst, True)

    def exchange(self, dst, src, mask):
        self.emit(0xef170000f0070000 | 7 << 34 | mask << 20 | src << 8 | dst, True)

    def reduce_sum(self, reg):
        for mask in (1, 2, 4):
            self.exchange(15, reg, mask)
            self.add(reg, reg, 15)

    def finish(self, reg, offset):
        self.emit(0xeedc200000070200 | offset << 20 | reg)
        code = self.pack()
        if len(code) > 1024:
            raise ValueError("SM61 code overlaps the launch descriptor")
        return code

    def pack(self):
        self.emit(EXIT)
        while len(self.ops) % 3:
            self.emit(NOP)
        code = bytearray()
        for i in range(0, len(self.ops), 3):
            controls, words = zip(*self.ops[i:i + 3])
            control = sum(c << (21 * j) for j, c in enumerate(controls))
            code.extend(struct.pack("<4Q", control, *words))
        return code


class Decoder:
    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.data = bytearray()
        self.steps = []
        self.reference = {}
        self.constants = {}

    def vector(self, values):
        offset = len(self.data)
        self.data.extend(struct.pack("<8f", *values))
        self.reference[offset] = values
        return offset

    def constant(self, k, reg, value):
        if value not in self.constants:
            self.constants[value] = len(self.data)
            self.data.extend(struct.pack("<f", value))
        k.load(reg, self.constants[value], True)

    def stage(self, name, k, reg, expected):
        offset = self.vector([math.nan] * WIDTH)
        self.reference[offset] = expected
        self.steps.append((name, k.finish(reg, offset), offset, expected))
        return offset

    def norm(self, name, x, gain):
        k = Kernel()
        k.load(8, x)
        k.mul(9, 8, 8)
        k.reduce_sum(9)
        self.constant(k, 10, 1 / WIDTH)
        k.mul(9, 9, 10)
        self.constant(k, 10, 1e-5)
        k.add(9, 9, 10)
        k.mufu(5, 9, 9)
        k.mul(9, 8, 9)
        k.load(10, gain)
        k.mul(9, 9, 10)
        v = self.reference[x]
        rms = math.sqrt(sum(t*t for t in v) / WIDTH + 1e-5)
        return self.stage(name, k, 9, [t*g/rms for t, g in zip(v, self.reference[gain])])

    def weights(self):
        # Signed bytes are packed by input column for consecutive lane accesses.
        offset = len(self.data)
        values = [self.rng.randint(-110, 110) for _ in range(WIDTH**2)]
        self.data.extend(struct.pack("<64b", *values))
        self.reference[offset] = values
        return offset

    def gemv(self, name, x, weights):
        k = Kernel()
        acc = 255
        for col in range(WIDTH):
            k.load(8, x + 4*col, True)
            k.emit(0xeed1200000070609 | (weights + WIDTH*col) << 20, True)
            k.emit(0x5cb8000000972a09, True)
            k.emit(0x598000000097080a | acc << 39)
            acc = 10
        self.constant(k, 11, 1/256)
        k.mul(10, 10, 11)
        w, v = self.reference[weights], self.reference[x]
        result = [sum(a*b for a, b in zip(v, w[row::WIDTH])) / 256 for row in range(WIDTH)]
        return self.stage(name, k, 10, result)

    def rope(self, name, x):
        k = Kernel()
        angles = [10000 ** (-2 * (i//2) / WIDTH) for i in range(WIDTH)]
        cos = [math.cos(a) for a in angles]
        sin = [math.sin(a) * (1 if i % 2 else -1) for i, a in enumerate(angles)]
        k.load(8, x)
        k.exchange(9, 8, 1)
        k.load(10, self.vector(cos))
        k.mul(8, 8, 10)
        k.load(10, self.vector(sin))
        k.mul(9, 9, 10)
        k.add(8, 8, 9)
        v = self.reference[x]
        return self.stage(name, k, 8, [v[i]*cos[i] + v[i^1]*sin[i] for i in range(WIDTH)])

    def softmax(self, q, keys):
        k = Kernel()
        k.load(8, q)
        scores = []
        for i, key in enumerate(keys):
            k.load(9, key)
            k.mul(10+i, 8, 9)
            k.reduce_sum(10+i)
            scores.append(sum(a*b for a, b in zip(self.reference[q], self.reference[key])) / math.sqrt(WIDTH))
        # The larger dot product is subtracted before scaling for EX2.
        k.binary(0x5c60078000070000, 12, 10, 11)
        self.constant(k, 13, math.log2(math.e) / math.sqrt(WIDTH))
        for reg in (10, 11):
            k.binary(0x5c58200000070000, reg, reg, 12)
            k.mul(reg, reg, 13)
            k.mufu(2, reg, reg)
        k.add(12, 10, 11)
        k.mufu(4, 12, 12)
        k.mul(10, 10, 12)
        exps = [math.exp(s - max(scores)) for s in scores]
        return self.stage("SOFTMAX P0", k, 10, [exps[0]/sum(exps)] * WIDTH)

    def attention(self, p, v0, v1):
        k = Kernel()
        k.load(8, p)
        self.constant(k, 9, 1.0)
        k.binary(0x5c58200000070000, 9, 9, 8)
        k.load(10, v0)
        k.mul(10, 10, 8)
        k.load(11, v1)
        k.mul(11, 11, 9)
        k.add(10, 10, 11)
        prob = self.reference[p][0]
        values = zip(self.reference[v0], self.reference[v1])
        return self.stage("ATTENTION", k, 10, [prob*a + (1-prob)*b for a, b in values])

    def silu(self, x):
        k = Kernel()
        k.load(8, x)
        self.constant(k, 9, -math.log2(math.e))
        k.mul(9, 9, 8)
        k.mufu(2, 9, 9)
        self.constant(k, 10, 1.0)
        k.add(9, 9, 10)
        k.mufu(4, 9, 9)
        k.mul(8, 8, 9)
        return self.stage("SILU", k, 8, [a/(1+math.exp(-a)) for a in self.reference[x]])

    def combine(self, name, x, y, product=False):
        k = Kernel()
        k.load(8, x)
        k.load(9, y)
        (k.mul if product else k.add)(8, 8, 9)
        pairs = zip(self.reference[x], self.reference[y])
        return self.stage(name, k, 8, [a*b if product else a+b for a, b in pairs])

    def build(self, tokens=(2, 5)):
        embeddings = [[self.rng.randint(-16, 16)/16 for _ in range(WIDTH)] for _ in range(WIDTH)]
        x0, x1 = [self.vector(embeddings[t]) for t in tokens]
        gain = self.vector([1 + i/32 for i in range(WIDTH)])
        n0 = self.norm("RMSNORM 0", x0, gain)
        n1 = self.norm("RMSNORM 1", x1, gain)
        wk, wv = self.weights(), self.weights()
        key0 = self.gemv("INT8 GEMV K0", n0, wk)
        key1 = self.gemv("INT8 GEMV K1", n1, wk)
        q = self.gemv("INT8 GEMV Q1", n1, self.weights())
        v0 = self.gemv("INT8 GEMV V0", n0, wv)
        v1 = self.gemv("INT8 GEMV V1", n1, wv)
        q = self.rope("ROPE Q1", q)
        key1 = self.rope("ROPE K1", key1)
        p = self.softmax(q, (key0, key1))
        context = self.attention(p, v0, v1)
        out = self.gemv("OUTPUT PROJECTION", context, self.weights())
        hidden = self.combine("ATTN RESIDUAL", x1, out)
        norm = self.norm("FFN RMSNORM", hidden, gain)
        gate = self.gemv("FFN GATE", norm, self.weights())
        up = self.gemv("FFN UP", norm, self.weights())
        gated = self.combine("SWIGLU", self.silu(gate), up, True)
        down = self.gemv("FFN DOWN", gated, self.weights())
        hidden = self.combine("FFN RESIDUAL", hidden, down)
        norm = self.norm("FINAL RMSNORM", hidden, gain)
        logits = self.gemv("LOGITS", norm, self.weights())
        token = max(range(WIDTH), key=self.reference[logits].__getitem__)
        blob = bytearray(HEADER.pack(len(self.data), len(self.steps), token))
        blob.extend(self.data)
        for name, code, offset, expected in self.steps:
            blob.extend(RECORD.pack(name.encode(), len(code), offset, *expected))
            blob.extend(code)
        return blob


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(Decoder(BIOS_SEED).build())
