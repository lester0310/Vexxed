"""Run with: python3 -m unittest discover -s tests"""
import datetime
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

    def test_a_task_with_an_area(self):
        root = self.project(GOOD.replace('title = "Later"', 'title = "Later"\n  area = "vexx"'))
        rows = {"docs/progress/functions/vexx.tsv": "# Player.cpp\nported\t40\tA\tA\t\nmissing\t40\tB\tB\t\n"}
        self.write(root, rows)
        _, s = g.build(root, "2026-01-02")
        files, _ = g.build(root, "2026-01-02")
        # One of three tasks is done, even though one of two functions is implemented.
        for theme in ("light", "dark"):
            phase = files[f"{g.IMAGES}/phase-{theme}.svg"]
            self.assertIn("33.3%", phase)
            self.assertIn("1 of 2 tracked functions", phase)
            self.assertIn("Step 1  ·  1/2 tasks", phase)
            milestones = files[f"{g.IMAGES}/milestones-{theme}.svg"]
            self.assertIn("1 / 2 functions, 0 / 1 tasks", milestones)
            self.assertIn(">0%</text>", milestones)
        self.assertIn("Original%20functions%20covered-1%20%2F%202-d29922", files[g.README])
        self.assertEqual(s["rows"][1]["tasks"][0]["note"], "1 of 2 functions are written or replaced; 1 missing. the first")
        done = (root / g.TASKS).read_text(encoding="utf-8").replace('status = "waiting"\n  note = "the first"', 'status = "done"\n  done = "2026-01-02"\n  proof = "x"')
        (root / g.TASKS).write_text(done, encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "still has 1 open"):
            g.build(root, "2026-01-02")
        self.write(root, {"docs/progress/functions/vexx.tsv": "# Player.cpp\nported\t40\tA\tA\t\n"})
        g.build(root, "2026-01-02")
        self.write(root, {"docs/progress/functions/sound.tsv": "# Sound.cpp\nmissing\t40\tB\tB\t\n"})
        with self.assertRaisesRegex(ValueError, "'sound' has open functions but no task"):
            g.build(root, "2026-01-02")

    def test_counts_and_current_milestone(self):
        _, s = g.build(self.project(), "2026-01-02")
        self.assertEqual((s["count"]["done"], s["total"]), (1, 3))
        self.assertEqual([r["state"] for r in s["rows"]], ["current", "next"])

    def test_a_later_milestone_can_be_the_current_one(self):
        tasks = GOOD.replace('goal = "Goal two"', 'goal = "Goal two"\nnow = true')
        _, s = g.build(self.project(tasks), "2026-01-02")
        self.assertEqual([r["state"] for r in s["rows"]], ["started", "current"])
        self.assertEqual(s["current"]["id"], "b")
        with self.assertRaises(ValueError):
            g.build(self.project(tasks.replace('goal = "Goal <one>"', 'goal = "Goal <one>"\nnow = true')), "2026-01-02")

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

    def test_history_keeps_every_change(self):
        root = self.project()
        self.write(root, g.build(root, "2026-01-02T10:00+00:00")[0])
        finished = GOOD.replace('status = "todo"', 'status = "done"\n  done = "2026-01-02"\n  proof = "seen"')
        (root / g.TASKS).write_text(finished, encoding="utf-8")
        self.write(root, g.build(root, "2026-01-02T11:00+00:00")[0])
        (root / g.TASKS).write_text(finished.replace('title = "Later"', 'title = "Much later"'), encoding="utf-8")
        history = g.read_lines(g.build(root, "2026-01-03T09:00+00:00")[0][g.HISTORY])
        self.assertEqual([h["time"][:13] for h in history], ["2026-01-02T10", "2026-01-02T11", "2026-01-03T09"])
        self.assertEqual(len(history[0]["changes"]), 3)
        self.assertEqual(history[1]["changes"], {"a / Open </script>": "done"})
        self.assertEqual(history[2]["changes"], {"b / Much later": "waiting", "b / Later": None})
        self.assertEqual(g.replay(history), {"a / Finished": "done", "a / Open </script>": "done", "b / Much later": "waiting"})

    def test_the_real_history_ends_with_the_real_tasks(self):
        s = g.summarize(g.load_tasks(ROOT / g.TASKS))
        history = g.read_history(ROOT / g.HISTORY)
        self.assertEqual(g.add_to_history(history, s, "2099-01-01T00:00+00:00"), history)
        times = [datetime.datetime.fromisoformat(h["time"]) for h in history]
        self.assertEqual(times, sorted(times))

    def test_bad_tasks_are_refused(self):
        for old, new in ((' proof = "seen"', ""), ('status = "todo"', 'status = "maybe"'), ('  note = "the first"', ""),
                         ('id = "b"', 'id = "a"'), ('title = "Later"', 'title = "Later"\n  owner = "x"'),
                         ('title = "Open </script>"', 'title = "Finished"')):
            with self.subTest(new=new), self.assertRaises(ValueError):
                g.build(self.project(GOOD.replace(old, new)), "2026-01-02")

    def test_text_cannot_break_the_page(self):
        page = g.build(self.project(), "2026-01-02")[0][g.DASHBOARD]
        data = re.search(r'<script id="data" type="application/json">(.*?)</script>', page, re.S).group(1)
        self.assertEqual(json.loads(data)["milestones"][0]["tasks"][1]["title"], "Open </script>")

    def test_percent_is_never_rounded_up_to_100(self):
        self.assertEqual(g.shown(99.99), "99.9%")
        self.assertEqual(g.shown(100), "100%")

    def test_shows_the_speed(self):
        root = self.project()
        entry = {"time": "2026-02-03T10:00+00:00", "computer": "<b>A", "parts": [{"name": "Hit test", "original_ns": 2, "port_ns": 1, "runs": 3}]}
        self.write(root, {g.SPEED: json.dumps(entry) + "\n"})
        page = g.build(root, "2026-01-02")[0][g.DASHBOARD]
        self.assertIn('"port_ns": 1', page)
        self.assertIn('"updated": "2026-02-03"', page)
        self.assertNotIn("<b>A", page)

    def test_shows_the_functions_of_the_original(self):
        root = self.project()
        self.assertNotIn("list of functions](docs", g.build(root, "2026-01-02")[0][g.README].split("progress:start")[1].split("progress:end")[0])
        rows = ["# A<b>.cpp", "ported\t9\tA\tA\t", "partly\t9\tB\tB\tC", "missing\t9\tD\tD\t", "small\t9\tE\tE\t", "# Done.cpp", "replaced\t9\tF\tF\t"]
        self.write(root, {g.list_functions.LISTS + "/vexx.tsv": "\n".join(rows) + "\n"})
        self.assertEqual(g.list_functions.summary(g.list_functions.read_lists(root)), [["Vexx", 2, 1, 1, 0, [["A<b>.cpp", 1, 1, 1, 0]]]])
        files, _ = g.build(root, "2026-01-02")
        self.assertIn("Of 4 functions", files[g.README])
        self.assertNotIn("A<b>.cpp", files[g.DASHBOARD])
        self.assertNotIn(g.SITE, files)
        self.write(root, {g.SITE: "<p>\n<!-- progress:start -->\nold\n<!-- progress:end -->\n</p>"})
        site = g.build(root, "2026-01-02")[0][g.SITE]
        self.assertIn("has 4 functions", site)
        self.assertNotIn("old", site)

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
