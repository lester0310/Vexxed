#!/usr/bin/env python3
"""Loads every level that has a start, on each disc image that is given, and reports those that fail. No window, no sound.

    python3 tools/check_levels.py orig/*.rvz orig/*.iso orig/*.bin
"""
import argparse
import collections
import concurrent.futures
import pathlib
import re
import subprocess
import sys
import tempfile


GAP = "WARNING: a link wants something of Vexx that the port does not do. "


def start_levels(build, disc):
    out = subprocess.run([build / "vexxed-files", disc, "levels"], capture_output=True, text=True, errors="replace").stdout
    return re.findall(r"objects, start\s+(data\\\S+\.atr)", out)


def run(build, disc, level, saves, frames, play):
    command = [build / "vexxed", disc, "--headless", "--no-mods", "--saves", saves, "--level", level, "--frames", str(frames)]
    if play:
        command.append("--play")
    try:
        done = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=300)
    except subprocess.TimeoutExpired:
        return level, "no end after 300 s", []
    lines = (done.stdout + done.stderr).splitlines()
    # What a link wanted of Vexx and the port left out (LevelLinks::MissingForVexx, KnowsLinkMode). The level still runs.
    gaps = sorted({line.split("does not do. ", 1)[1] for line in lines if line.startswith(GAP)})
    if done.returncode == 0:
        return level, None, gaps
    errors = [line for line in lines if line.startswith("ERROR")]
    return level, errors[0] if errors else f"ended with {done.returncode}", gaps


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("discs", nargs="+")
    parser.add_argument("--build", default="build/release", type=pathlib.Path)
    parser.add_argument("--frames", default=60, type=int)
    parser.add_argument("--view", action="store_true", help="only show the levels, without playing them")
    parser.add_argument("--strict", action="store_true", help="also fail when a link wants something of Vexx that the port does not do")
    options = parser.parse_args()
    failed = False
    with tempfile.TemporaryDirectory() as folder:
        saves = pathlib.Path(folder, "saves")
        saves.mkdir()
        for disc in options.discs:
            levels = start_levels(options.build, disc)
            with concurrent.futures.ThreadPoolExecutor(4) as pool:
                results = pool.map(lambda level: run(options.build, disc, level, saves, options.frames, not options.view), levels)
                bad = collections.defaultdict(list)
                missing = collections.defaultdict(list)
                for level, error, gaps in results:
                    if error:
                        bad[error].append(level)
                    for gap in gaps:
                        missing[gap].append(level)
            count = sum(map(len, bad.values()))
            print(f"{disc}: {len(levels)} levels with a start, {count} failed")
            for error, names in bad.items():
                print(f"  {error} ({len(names)}, such as {names[0]})")
            for gap, names in sorted(missing.items()):
                print(f"  a link wants of Vexx what the port does not do: {gap} ({len(names)}, such as {names[0]})")
            failed = failed or (options.strict and bool(missing))
            failed = failed or count > 0 or not levels
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
