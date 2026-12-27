"""Checks tools/check_scenes.py BMP reading and comparison. Run: python3 -m unittest discover -s tests"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import check_scenes as cs  # noqa: E402


class CheckScenesTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = Path(folder.name)

    def test_bmp_round_trip(self):
        # 3x2 image ensures row padding is exercised (3 * 3 = 9 bytes -> stride 12).
        rgb = bytes([
            255, 0, 0,   0, 255, 0,   0, 0, 255,
            10, 20, 30,  40, 50, 60,  70, 80, 90,
        ])
        path = self.dir / "a.bmp"
        cs.write_bmp(path, 3, 2, rgb)
        w, h, out = cs.read_bmp(path)
        self.assertEqual((w, h, out), (3, 2, rgb))

    def test_compare_exact_and_tolerance(self):
        rgb_a = bytes([10, 20, 30,  100, 110, 120])
        rgb_b = bytes([10, 21, 30,  100, 110, 120])
        a = self.dir / "a.bmp"
        b = self.dir / "b.bmp"
        diff = self.dir / "diff.bmp"
        cs.write_bmp(a, 2, 1, rgb_a)
        cs.write_bmp(b, 2, 1, rgb_b)

        ok, info = cs.compare_bmps(a, a, tolerance=0)
        self.assertTrue(ok)
        self.assertTrue(info["exact"])

        ok, info = cs.compare_bmps(a, b, tolerance=0, diff_path=diff)
        self.assertFalse(ok)
        self.assertEqual((info["max_diff"], info["diff_pixels"]), (1, 1))
        self.assertTrue(diff.exists())

        ok, info = cs.compare_bmps(a, b, tolerance=1)
        self.assertTrue(ok)
        self.assertFalse(info["exact"])
        self.assertEqual((info["max_diff"], info["diff_pixels"]), (1, 0))

    def test_compare_size_mismatch(self):
        a = self.dir / "a.bmp"
        b = self.dir / "b.bmp"
        cs.write_bmp(a, 2, 1, bytes(6))
        cs.write_bmp(b, 1, 2, bytes(6))
        ok, info = cs.compare_bmps(a, b, tolerance=0)
        self.assertFalse(ok)
        self.assertIn("size_mismatch", info)


if __name__ == "__main__":
    unittest.main()
