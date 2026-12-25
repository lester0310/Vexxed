#!/usr/bin/env python3
"""Counts how much of the game's code already compiles for this computer, and why the rest does not.

  python3 tools/check_game_code.py            the version in extern/vexx-decompiled
  python3 tools/check_game_code.py <folder>   another folder of Vexx Decompiled

Changes nothing in that folder. Needs clang. A file that compiles can still be wrong: see docs/notes/game-code-trial.md.
"""
import argparse
import collections
import concurrent.futures
import os
import re
import subprocess
import sys
from pathlib import Path

SUBMODULE = Path(__file__).resolve().parent.parent / "extern/vexx-decompiled"

# The first one that fits counts.
REASONS = [
    ("GameCube assembly", r"\basm\b|instruction|directive|top.level declarator|unqualified-id|register name"),
    ("operator new with a 32-bit size", r"operator new(\[\])?' takes type size_t|non-allocating placement new"),
    ("A pointer is turned into a 32-bit number", r"cast from pointer to smaller type"),
    ("The size of a type is checked", r"negative size|array is too large"),
    ("GameCube-only types", r"unknown machine mode|unknown type name|undeclared identifier"),
]


def reason(messages):
    errors = "\n".join(re.findall(r"error: (.*)", messages))
    return next((name for name, pattern in REASONS if re.search(pattern, errors)), "Something else")


def compile_file(folder, path):
    command = ["clang", "-fsyntax-only", "-w", "-ferror-limit=0", "-fno-builtin", "-fno-exceptions", "-DNDEBUG=1",
               "-std=gnu++98" if path.suffix == ".cpp" else "-std=gnu99", "-I", folder / "include", "-I", folder / "src", path]
    result = subprocess.run(command, capture_output=True, text=True, errors="replace")
    return path.name, None if result.returncode == 0 else reason(result.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("folder", type=Path, nargs="?", default=SUBMODULE, help="folder of Vexx Decompiled")
    parser.add_argument("--list", action="store_true", help="also name the files that do not compile")
    args = parser.parse_args()
    files = sorted(p for p in (args.folder / "src/game").glob("*") if p.suffix in (".c", ".cpp"))
    if not files:
        sys.exit("ERROR: no source files in {}\nIf it is the submodule, run: git submodule update --init --recursive".format(args.folder / "src/game"))
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        results = list(pool.map(lambda p: compile_file(args.folder.resolve(), p.resolve()), files))
    failed = [(name, why) for name, why in results if why]
    good = len(results) - len(failed)
    print("{:,} of {:,} files compile ({:.1f}%)".format(good, len(results), 100 * good / len(results)))
    for why, count in collections.Counter(why for _, why in failed).most_common():
        print("{:6,}  {}".format(count, why))
        if args.list:
            print("        " + ", ".join(name for name, w in failed if w == why))


if __name__ == "__main__":
    main()
