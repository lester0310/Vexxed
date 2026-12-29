"""Checks tools/list_functions.py. Run: python3 -m unittest discover -s tests"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import list_functions as lf  # noqa: E402

SPLITS = """game/Region.cpp:
\t.text       start:0x80000000 end:0x80000200

game/sdk_os.cpp:
\t.text       start:0x80000200 end:0x80000300
"""
SYMBOLS = """ApplyTo__7CRegionFR6CActorf = .text:0x80000000; // type:function size:0x100
Strength__7CRegionCFv = .text:0x80000100; // type:function size:0x8
__dt__7CRegionFv = .text:0x80000108; // type:function size:0x40
OSInit = .text:0x80000200; // type:function size:0x80
lbl_1 = .data:0x80000400; // type:object size:0x4
"""


class Functions(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.decomp("config/GJXP51/splits.txt", SPLITS)
        self.decomp("config/GJXP51/symbols.txt", SYMBOLS)

    def decomp(self, path, text):
        (self.root / path).parent.mkdir(parents=True, exist_ok=True)
        (self.root / path).write_text(text, encoding="utf-8")

    def save(self, lists):
        for key, functions in lists.items():
            self.decomp(f"{lf.LISTS}/{key}.tsv", lf.list_text(functions) if functions else "")

    def test_first_marks(self):
        lists = lf.update(self.root, self.root)
        self.assertEqual([f.mark for f in lists["levels"]], ["unchecked", "small", "generated"])
        self.assertEqual([f.mark for f in lists["libraries"]], ["replaced"])

    def test_dashboard_counts_exclude_library_replacements(self):
        lists = lf.update(self.root, self.root)
        lists["levels"][0] = lists["levels"][0]._replace(mark="replaced")
        lists["levels"][1] = lists["levels"][1]._replace(mark="ported")
        overview = lf.overview(lists)
        self.assertIn("tracks **2** functions", overview)
        self.assertIn("**1** are ported and **1** are replaced", overview)
        self.assertIn("**All 4 functions** | 1 | 2 |", overview)

    def test_marks_stay_when_a_function_moves(self):
        self.save(lf.update(self.root, self.root))
        path = self.root / lf.LISTS / "levels.tsv"
        text = path.read_text(encoding="utf-8")
        path.write_text(text.replace("unchecked\t256\tCRegion::ApplyTo\tApplyTo__7CRegionFR6CActorf\t",
                                     "partly\t256\tCRegion::ApplyTo\tApplyTo__7CRegionFR6CActorf\tonly Vexx"), encoding="utf-8")
        self.decomp("config/GJXP51/splits.txt", SPLITS.replace("Region.cpp", "Regions.cpp"))
        found = lf.update(self.root, self.root)["levels"][0]
        self.assertEqual((found.file, found.mark, found.note), ("Regions.cpp", "partly", "only Vexx"))

    def test_bad_lines_are_refused(self):
        for line in ("maybe\t1\ta\ta\t", "ported\tx\ta\ta\t", "ported\t1\ta\ta", "partly\t1\ta\ta\t"):
            self.decomp(f"{lf.LISTS}/vexx.tsv", "# A.cpp\n" + line + "\n")
            with self.subTest(line=line), self.assertRaises(ValueError):
                lf.read_lists(self.root)

    def test_names(self):
        self.assertEqual(lf.readable("ApplyTo__7CRegionFR6CActorf"), "CRegion::ApplyTo")
        self.assertEqual(lf.readable("__ct__Q27CRegion17CRegionPathEffectFv"), "CRegion::CRegionPathEffect::CRegionPathEffect")
        self.assertEqual(lf.readable("__dt__7CRegionFv"), "CRegion::~CRegion")
        self.assertEqual(lf.readable("CRegion::SetupPath"), "CRegion::SetupPath")
        self.assertEqual(lf.readable("OSInit"), "OSInit")

    def test_the_real_list_is_up_to_date(self):
        lists = lf.read_lists(lf.ROOT)
        self.assertGreater(sum(len(f) for f in lists.values()), 10000)
        text = (lf.ROOT / lf.OVERVIEW).read_text(encoding="utf-8")
        self.assertEqual(lf.with_overview(text, lists), text)


if __name__ == "__main__":
    unittest.main()
