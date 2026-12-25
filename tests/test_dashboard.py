"""Run with: python3 -m unittest discover -s tests"""
import json
import re
import sys
import tempfile
import unittest
import xml.dom.minidom
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import generate_dashboard as g  # noqa: E402

GOOD = """
[[milestone]]
id = "a"
title = "First"
goal = "Goal <one>"
  [[milestone.task]]
  title = "Finished"
  status = "done"
  done = "2026-01-02"
  proof = "seen"
  [[milestone.task]]
  title = "Open </script>"
  status = "todo"
[[milestone]]
id = "b"
title = "Second"
goal = "Goal two"
  [[milestone.task]]
  title = "Later"
  status = "waiting"
  note = "the first"
"""


class Dashboard(unittest.TestCase):
    def project(self, tasks=GOOD):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        (root / "docs/progress").mkdir(parents=True)
        (root / g.TASKS).write_text(tasks, encoding="utf-8")
        (root / g.README).write_text((ROOT / g.README).read_text(encoding="utf-8"), encoding="utf-8")
        return root

    def write(self, root, files):
        for path, content in files.items():
            (root / path).parent.mkdir(parents=True, exist_ok=True)
            (root / path).write_text(content, encoding="utf-8")

    def test_the_real_files_are_valid(self):
        files, s = g.build(ROOT, "2026-01-01")
        self.assertEqual(s["total"], sum(s["count"].values()))
        for path, content in files.items():
            if path.endswith(".svg"):
                xml.dom.minidom.parseString(content)

    def test_counts_and_current_milestone(self):
        _, s = g.build(self.project(), "2026-01-02")
        self.assertEqual((s["count"]["done"], s["total"]), (1, 3))
        self.assertEqual([r["state"] for r in s["rows"]], ["current", "next"])

    def test_everything_done(self):
        tasks = GOOD.split("[[milestone]]\nid = \"b\"")[0].split("  [[milestone.task]]\n  title = \"Open")[0]
        files, s = g.build(self.project(tasks), "2026-01-02")
        self.assertIsNone(s["current"])
        self.assertIn("100%", files[g.IMAGES + "/phase-light.svg"])

    def test_a_second_run_changes_nothing(self):
        root = self.project()
        self.write(root, g.build(root, "2026-01-02")[0])
        for path, content in g.build(root, "2026-01-09")[0].items():
            self.assertEqual((root / path).read_text(encoding="utf-8"), content, path)

    def test_history_keeps_one_entry_for_each_day(self):
        root = self.project()
        self.write(root, g.build(root, "2026-01-02")[0])
        (root / g.TASKS).write_text(GOOD.replace('status = "todo"', 'status = "done"\n  done = "2026-01-02"\n  proof = "seen"'), encoding="utf-8")
        same_day = g.read_lines(g.build(root, "2026-01-02")[0][g.HISTORY])
        self.assertEqual([(h["date"], h["done"]) for h in same_day], [("2026-01-02", 2)])
        next_day = g.read_lines(g.build(root, "2026-01-03")[0][g.HISTORY])
        self.assertEqual([(h["date"], h["done"]) for h in next_day], [("2026-01-02", 1), ("2026-01-03", 2)])

    def test_bad_tasks_are_refused(self):
        for old, new in ((' proof = "seen"', ""), ('status = "todo"', 'status = "maybe"'), ('  note = "the first"', ""),
                         ('id = "b"', 'id = "a"'), ('title = "Later"', 'title = "Later"\n  owner = "x"')):
            with self.subTest(new=new), self.assertRaises(ValueError):
                g.build(self.project(GOOD.replace(old, new)), "2026-01-02")

    def test_text_cannot_break_the_page(self):
        page = g.build(self.project(), "2026-01-02")[0][g.DASHBOARD]
        data = re.search(r'<script id="data" type="application/json">(.*?)</script>', page, re.S).group(1)
        self.assertEqual(json.loads(data)["milestones"][0]["tasks"][1]["title"], "Open </script>")

    def test_percent_is_never_rounded_up_to_100(self):
        self.assertEqual(g.shown(99.99), "99.9%")
        self.assertEqual(g.shown(100), "100%")

    def test_reads_the_figures_of_the_decompilation(self):
        root = self.project()
        (root / "analysis-notes").mkdir()
        line = {"time": "2026-01-05 10:00 UTC", "matched_bytes": 9, "total_bytes": 10, "functions_named": 6, "functions_nameable": 10, "data": [3, 10]}
        (root / "analysis-notes/dashboard-history.jsonl").write_text(json.dumps(line) + "\n", encoding="utf-8")
        files, _ = g.build(root, "2026-01-02", root)
        self.assertEqual(json.loads(files[g.DECOMP]), {"date": "2026-01-05", "code": [9, 10], "names": [6, 10], "data": [3, 10]})
        self.assertIn("90.0% of its code", files[g.README])


if __name__ == "__main__":
    unittest.main()
