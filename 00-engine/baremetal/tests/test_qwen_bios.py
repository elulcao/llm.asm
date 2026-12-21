"""BIOS profile checks with sparse ASML files and the production assembler."""

import platform
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bios"))
import qwen_build


def sparse_model(path, dim, hidden, layers, heads, q4, stride, size):
    embed = 9_973_952
    start = embed + 151936 * dim * (9 if q4 else 17) // 16
    header = struct.pack("<10I2f4I8Q", 0x4c4d5341, 4 if q4 else 2, dim, hidden,
                         layers, heads, 8, 128, 151936, 4096, 1e-6, 1e6, 151643, 151645,
                         0x7ffff, 31 if q4 else 7, 128, embed, start, stride,
                         size - dim*4, size, 0, 127 if q4 else 0)
    with path.open("wb") as f:
        f.write(header)
        f.truncate(size)


class BiosProfileTest(unittest.TestCase):
    def test_auto_selector(self):
        with tempfile.TemporaryDirectory() as folder:
            obj = Path(folder) / "selector.o"
            exe = Path(folder) / "selector"
            subprocess.run(["nasm", "-Werror", "-f", "elf64", "tests/qwen_auto.asm",
                            "-o", obj], check=True)
            if sys.platform != "linux" or platform.machine() != "x86_64":
                self.skipTest("selector execution requires x86_64 Linux")
            subprocess.run(["ld", "-o", exe, obj], check=True)
            subprocess.run([exe], check=True)

    def test_images(self):
        profiles = [
            (1024, 3072, 28, 16, False, 16720896, 643469504),
            (1024, 3072, 28, 16, True, 8856576, 345477312),
            (2048, 6144, 28, 16, False, 53494784, 1838448832),
            (2048, 6144, 28, 16, True, 28328960, 978223296),
            (2560, 9728, 36, 32, True, 56792064, 2273286336),
        ]
        with tempfile.TemporaryDirectory() as folder:
            model = Path(folder) / "test.asmbin"
            for profile in profiles:
                with self.subTest(profile=profile):
                    sparse_model(model, *profile)
                    subprocess.run([sys.executable, "bios/qwen_build.py", "--model", model,
                                    "--check-only"], check=True)
                    payload = Path("build/qwen/payload.bin").read_bytes()
                    dim, hidden, layers, heads, q4, _, size = profile
                    self.assertIn(struct.pack("<I", size), payload)
                    self.assertIn(b"Q4_0" if q4 else b"Q8_0", payload)
                    code = Path("build/qwen/projections.inc").read_text()
                    self.assertEqual(code.count("_end:"), len({dim, hidden, heads*128}))
                    for width in {dim, hidden, heads*128}:
                        self.assertIn(f"q8_{width}:", code)

    def test_cache_windows(self):
        with tempfile.TemporaryDirectory() as folder:
            model = Path(folder) / "4b.asmbin"
            stride = 56_792_064
            sparse_model(model, 2560, 9728, 36, 32, True, stride, 2_273_286_336)
            _, header = qwen_build.validate(model, False)
            embed, layers, _, norm = struct.unpack_from("<4Q", header, 72)
            failed = 0x19c550c0 - embed + 0x4000000
            self.assertEqual(failed, 0x1d2d2000)
            base, limit = qwen_build.cache_window(header, full_vram=True)
            self.assertGreater(base, 0x1dfffffc)
            self.assertLessEqual(base + norm - embed, min(limit, 1 << 32))
            base, limit = qwen_build.cache_window(header)
            self.assertEqual(base, 64 << 20)
            self.assertLessEqual(limit, failed)
            self.assertEqual((limit - base) // stride, 7)
            self.assertLess(layers + 7 * stride, norm)
            for mode in ("--low-vram", "--full-vram", "--stage-only", "--auto"):
                subprocess.run([sys.executable, "bios/qwen_build.py", "--model", model,
                                mode, "--check-only"], check=True)
                payload = Path("build/qwen/payload.bin").read_bytes()
                base_mib = 512 if mode == "--full-vram" else 64
                self.assertIn(b"\xb9" + struct.pack("<I", base_mib << 20) + b"\x48\x89", payload)
                self.assertIn(b"TRAP=", payload)
                self.assertEqual(b"  /  STAGED" in payload, mode == "--stage-only")
                self.assertEqual(b"  /  AUTO" in payload, mode == "--auto")
                self.assertEqual(b"Direct SM61 projections selected." in payload, mode == "--auto")

    def test_reject_incompatible_layout(self):
        with tempfile.TemporaryDirectory() as folder:
            model = Path(folder) / "bad.asmbin"
            for offset, value in ((4, 2), (8, 2048), (60, 15), (60, 63), (88, 0),
                                  (96, 0), (104, 0), (112, 64), (120, 63)):
                with self.subTest(offset=offset, value=value):
                    sparse_model(model, 2560, 9728, 36, 32, True, 56792064, 2273286336)
                    with model.open("r+b") as f:
                        f.seek(offset)
                        f.write(struct.pack("<I", value))
                    with self.assertRaises(ValueError):
                        qwen_build.validate(model, False)


if __name__ == "__main__":
    unittest.main()
