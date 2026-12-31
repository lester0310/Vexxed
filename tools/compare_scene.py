#!/usr/bin/env python3
"""Play scenes in the port that were recorded from the original game, and compare the two.

    python3 tools/compare_scene.py orig/rom.rvz                      all scenes of tests/scenes, one line each
    python3 tools/compare_scene.py orig/rom.rvz tests/scenes/pole    one scene, with all that differs

The folder of a scene holds:
    level.txt      the file of the level, such as data\\levels\\world1\\level3\\temple\\temple.atr
    input.txt      the input script (src/input/input_script.hpp), with only what the original's controller has
    original.tsv   the trace of the original game, written by tools/record_original.py
    start.txt      optional: x y z degrees of his feet at the start; without it, he stands at the start of the level
    settle.txt     optional: the seconds that he stands there before the scene begins (2); 0 if it begins in the air
    known.txt      optional: why the scene differs. It is then no failure, but it is one if the scene has become the same
    limits.txt     optional: more options for tools/compare_traces.py, such as --place 0.5

Both games start at the same place in the first frame of the level. No window, no sound. See docs/notes/compare.md.
"""
import argparse
import concurrent.futures
import pathlib
import shlex
import subprocess
import sys
import tempfile

from record_original import before, read_script, read_settle, read_start

ROOT = pathlib.Path(__file__).resolve().parent.parent


def play(scene, options):
    """Plays the scene in the port. Returns whether it is the same as the original, and what tools/compare_traces.py says."""
    original = scene / "original.tsv"
    for needed in (original, scene / "level.txt", scene / "input.txt"):
        if not needed.exists():
            return False, "ERROR: {} is missing".format(needed)
    frames = [line.split("\t") for line in original.read_text(encoding="utf-8").splitlines() if "\t" in line]
    if not frames:
        return False, "ERROR: {} has no frames".format(original)
    settle, start = read_settle(scene), read_start(scene)
    # A little longer than the original, so that the compared time is all of it
    count = round((float(frames[-1][0]) + settle) * 60) + 10
    script = before(scene) + [(begin + settle, end + settle, name, value) for begin, end, name, value in read_script(scene / "input.txt")]
    limits = shlex.split((scene / "limits.txt").read_text(encoding="utf-8")) if (scene / "limits.txt").exists() else []
    with tempfile.TemporaryDirectory() as folder:
        whole, trace = pathlib.Path(folder, "whole.tsv"), scene / "port.tsv" if options.keep else pathlib.Path(folder, "port.tsv")
        keys = pathlib.Path(folder, "input.txt")
        keys.write_text("".join("{:.4f} {:.4f} {} {}\n".format(*line) for line in script), encoding="utf-8")
        # The stick is meant as the camera sees it. That of the original steers both, so that only what Vexx does is compared.
        steer = pathlib.Path(folder, "steer.txt")
        steer.write_text("-\n" * round(settle * 60) + "".join(frame[9] + "\n" for frame in frames), encoding="utf-8")
        saves = pathlib.Path(folder, "saves")
        saves.mkdir()
        command = [options.build / "vexxed", options.disc, "--headless"] + (["--mod", options.mod] if options.mod else ["--no-mods"]) + ["--play", "--saves", saves,
                   "--level", (scene / "level.txt").read_text(encoding="utf-8").strip(), "--input", keys, "--frames", str(count),
                   "--trace", whole, "--steer", steer] + (["--from", ",".join(map(str, start))] if start else [])
        done = subprocess.run(command, capture_output=True, text=True, errors="replace")
        if done.returncode or not whole.exists():
            return False, "ERROR: the port ended with {}\n{}".format(done.returncode, (done.stdout + done.stderr)[-800:])
        # The scene begins when he has settled.
        lines = [line.split("\t", 1) for line in whole.read_text(encoding="utf-8").splitlines() if "\t" in line][round(settle * 60):]
        trace.write_text("l port\n" + "".join("{:.4f}\t{}\n".format(index / 60, line[1]) for index, line in enumerate(lines)), encoding="utf-8")
        done = subprocess.run([sys.executable, ROOT / "tools/compare_traces.py", original, trace] + limits, capture_output=True, text=True)
        return done.returncode == 0, (done.stdout + done.stderr).strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("disc")
    parser.add_argument("scenes", nargs="*", type=pathlib.Path)
    parser.add_argument("--build", default=ROOT / "build/release", type=pathlib.Path)
    parser.add_argument("--mod", type=pathlib.Path, help="a mod that has the level of the scenes, see tools/physics_level.py")
    parser.add_argument("--keep", action="store_true", help="leave the port's trace in the scene's folder, as port.tsv")
    options = parser.parse_args()
    scenes = options.scenes or sorted(path.parent for path in (ROOT / "tests/scenes").glob("*/input.txt"))
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        results = list(pool.map(lambda scene: play(scene, options), scenes))
    failed = 0
    for scene, (same, report) in zip(scenes, results):
        known = (scene / "known.txt").read_text(encoding="utf-8").strip() if (scene / "known.txt").exists() else ""
        wrong = report.startswith("ERROR") or same == bool(known)
        failed += wrong
        text = "the same" if same and not known else "THE SAME NOW: remove known.txt" if same else "differs, known: " + known if known else "DIFFERENT"
        print("{}: {}".format(scene.name, text))
        if options.scenes or (wrong and not same):
            print("    " + report.replace("\n", "\n    "))
    print("{} scenes, {} not as expected".format(len(scenes), failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
