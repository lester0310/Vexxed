#!/usr/bin/env python3
"""Compare the original game's code with the port's version: same results? Which one is faster?

  python3 tools/compare_speed.py <disc image>           build what is needed, compare, and show the results
  python3 tools/compare_speed.py <disc image> --save    also add them to the Performance tab of the dashboard

Needs what the port needs to build, and Clang. Close other programs first: they make the times unreliable.
"""
import argparse
import datetime
import json
import platform
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build/game-code"
SPEED = ROOT / "docs/progress/speed.jsonl"


def computer():
    """The processor and the system, such as "Apple M6, macOS"."""
    system = {"Darwin": "macOS"}.get(platform.system(), platform.system())
    name = platform.processor() or platform.machine()
    try:
        if system == "macOS":
            name = subprocess.run(["sysctl", "-n", "machdep.cpu.brand_string"], capture_output=True, text=True, check=True).stdout.strip()
        elif system == "Linux":
            name = next(line.split(":", 1)[1].strip() for line in open("/proc/cpuinfo", encoding="utf-8") if line.startswith("model name"))
    except (OSError, StopIteration, subprocess.CalledProcessError):
        pass
    return "{}, {}".format(name, system)


def run(command):
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    if result.returncode:
        sys.exit("ERROR: {} failed\n{}".format(" ".join(map(str, command)), (result.stdout + result.stderr)[-3000:]))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("disc", type=Path, help="your own disc image")
    parser.add_argument("--save", action="store_true", help="add the results to the dashboard")
    args = parser.parse_args()
    if not args.disc.is_file():
        sys.exit("ERROR: no such file: {}".format(args.disc))

    print("Building...")
    run(["cmake", "--preset", "release", "-B", BUILD, "-DVEXXED_GAME_CODE=ON"])
    run(["cmake", "--build", BUILD, "--target", "vexxed-compare"])
    print("Comparing...\n")
    program = BUILD / ("vexxed-compare.exe" if platform.system() == "Windows" else "vexxed-compare")
    result = subprocess.run([program, args.disc.resolve(), "--json"], stdout=subprocess.PIPE, text=True)
    parts = [json.loads(line) for line in result.stdout.splitlines()]
    if not parts:
        sys.exit(1)  # the program has said why

    for p in parts:
        faster = 100 * (p["original_ns"] / p["port_ns"] - 1)
        print(p["name"])
        print("  Original   {:8,.0f} ns".format(p["original_ns"]))
        print("  Port       {:8,.0f} ns   {:.0f}% {}".format(p["port_ns"], abs(faster), "faster" if faster >= 0 else "SLOWER"))
        print("  Results    {}".format("all {:,} the same".format(p["runs"]) if not p["different"] else
                                       "{:,} of {:,} DIFFERENT".format(p["different"], p["runs"])))
    if not all(p["reliable"] for p in parts):
        sys.exit("\nThe computer was busy, so the times are not reliable. Close other programs and try again." +
                 ("\nNothing was saved." if args.save else ""))
    if any(p["different"] for p in parts):
        sys.exit("\nThe port must give the same results as the original." + (" Nothing was saved." if args.save else ""))
    if args.save:
        entry = {"time": datetime.datetime.now().astimezone().isoformat(timespec="minutes"), "computer": computer(),
                 "parts": [{k: v for k, v in p.items() if k not in ("different", "reliable")} for p in parts]}
        with open(SPEED, "a", encoding="utf-8") as file:
            file.write(json.dumps(entry) + "\n")
        subprocess.run([sys.executable, ROOT / "tools/generate_dashboard.py"], check=True)


if __name__ == "__main__":
    main()
