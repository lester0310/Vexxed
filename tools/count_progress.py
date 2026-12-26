#!/usr/bin/env python3
"""Counts the marks in docs/PORTING-PROGRESS.md and writes its overview again.

Run it after changing a mark:  python3 tools/count_progress.py
With --check it changes nothing, and fails if the overview is out of date.
"""

import re
import sys
from pathlib import Path

FILE = Path(__file__).resolve().parent.parent / "docs" / "PORTING-PROGRESS.md"
MARKS = ["✅", "🟡", "⬜", "➖"]
HEADER = "| Part | Original code | ✅ | 🟡 | ⬜ | ➖ |\n|---|---:|---:|---:|---:|---:|\n"

# Compiled size in KB of the original's code for each chapter, estimated on 2026-12-26 from the names of its functions.
SIZES = {1: 250, 2: 65, 3: 175, 4: 65, 5: 140, 6: 325, 7: 75, 8: 135, 9: 170, 10: 220, 11: 110, 12: 130, 13: 35, 14: 20,
         15: 30, 16: 440}


def count(text):
    """The number and title of each chapter, and how often each mark is in it."""
    for number, title, body in re.findall(r"^## (\d+)\. (.+?)\n(.*?)(?=^## |\Z)", text, re.M | re.S):
        # The mark is the second cell of a row.
        found = re.findall(r"^\|[^|\n]+\| (\S+) \|", body, re.M)
        yield int(number), title, [found.count(mark) for mark in MARKS]


def overview(text):
    rows, total = [], [0] * len(MARKS)
    for number, title, counts in count(text):
        total = [a + b for a, b in zip(total, counts)]
        anchor = re.sub(r"[^\w -]", "", f"{number}. {title}".lower()).replace(" ", "-")
        cells = " | ".join(str(n) if n else "" for n in counts)
        rows.append(f"| [{title}](#{anchor}) | {SIZES[number]} KB | {cells} |")
    rows.append("| **Together** | | " + " | ".join(f"**{n}**" for n in total) + " |")
    return HEADER + "\n".join(rows) + "\n"


def main():
    text = FILE.read_text(encoding="utf-8")
    start = text.index(HEADER)
    end = text.index("\n\n", start) + 1
    new = text[:start] + overview(text) + text[end:]
    if "--check" in sys.argv[1:]:
        if new != text:
            sys.exit("docs/PORTING-PROGRESS.md: the overview is out of date. Run python3 tools/count_progress.py")
        print("The overview is up to date.")
        return
    FILE.write_text(new, encoding="utf-8")
    print(overview(text))


if __name__ == "__main__":
    main()
