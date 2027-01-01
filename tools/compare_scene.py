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


GONE_APART = 0.5  # seconds between the two games when an object is taken or destroyed


def compare_objects(scene, port, skipped, keep):
    """The places of the objects of watch.txt in both games. Returns whether they are the same, and a line for each object."""
    original = scene / "original_objects.tsv"
    if not original.exists() or not port.exists():
        return False, "ERROR: {} is missing".format(original if not original.exists() else "the port's file of objects")
    # objects_limit.txt: how far apart they may be, and then the axes that count if not all ("0.05 y": only the height, for
    # what the game throws in a random direction).
    words = (scene / "objects_limit.txt").read_text(encoding="utf-8").split() if (scene / "objects_limit.txt").exists() else []
    # "1 path": how far they have gone since the scene began, for what walks in a random direction.
    by_path = words[1:] == ["path"]
    limit, axes = float(words[0]) if words else 0.25, [0, 1, 2] if by_path else ["xyz".index(axis) for axis in (words[1] if len(words) > 1 else "xyz")]
    read = lambda path: [line.split("\t") for line in path.read_text(encoding="utf-8").splitlines()]
    first, second = read(original), read(port)
    names = [title[:-2] for title in first[0][1::3]]
    second = second[:1] + second[1 + skipped:]
    if keep:
        (scene / "port_objects.tsv").write_text("\n".join("\t".join(["{:.4f}".format(index / 60)] + line[1:]) if index >= 0 else "\t".join(line)
                                                           for index, line in enumerate(second, -1)) + "\n", encoding="utf-8")
    same, lines = True, []
    for number, name in enumerate(names):
        most, since, moved, gone, start, earlier, gone_far = 0.0, None, 0.0, [None, None], None, None, [0.0, 0.0]
        for a, b in zip(first[1:], second[1:]):
            cells = a[1 + 3 * number:4 + 3 * number], b[1 + 3 * number:4 + 3 * number]
            for game in (0, 1):
                if cells[game][0] == "-" and gone[game] is None:
                    gone[game] = float(a[0])
            if "-" in (cells[0][0], cells[1][0]):
                continue
            place, other = [float(value) for value in cells[0]], [float(value) for value in cells[1]]
            start = start or place
            apart = sum((place[axis] - other[axis]) ** 2 for axis in axes) ** 0.5
            if by_path:
                if earlier:
                    for game, now in enumerate((place, other)):
                        gone_far[game] += sum((x - y) ** 2 for x, y in zip(now, earlier[game])) ** 0.5
                earlier = (place, other)
                apart = abs(gone_far[0] - gone_far[1])
            moved = max(moved, sum((x - y) ** 2 for x, y in zip(place, start)) ** 0.5)
            most = max(most, apart)
            if apart > limit and since is None:
                since = float(a[0])
        text = "{}: moves {:.2f} m in the original, up to {:.3f} {} apart".format(name, moved, most, "m of way" if by_path else "m")
        if since is not None:
            text += ", DIFFERENT from {:.2f} s (allowed {})".format(since, limit)
        if gone != [None, None]:
            text += "; gone at {} in the original and at {} in the port".format(*("{:.2f} s".format(time) if time is not None else "no time" for time in gone))
            if None in gone or abs(gone[0] - gone[1]) > GONE_APART:
                since = since or 0.0
                text += ", DIFFERENT (allowed {} s)".format(GONE_APART)
        same = same and since is None
        lines.append(text)
    return same, "\n".join(lines)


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
        watch, things = scene / "watch.txt", pathlib.Path(folder, "objects.tsv")
        if watch.exists():
            command += ["--trace-objects", things, "--watch", ",".join(watch.read_text(encoding="utf-8").split())]
        done = subprocess.run(command, capture_output=True, text=True, errors="replace")
        if done.returncode or not whole.exists():
            return False, "ERROR: the port ended with {}\n{}".format(done.returncode, (done.stdout + done.stderr)[-800:])
        # The scene begins when he has settled.
        lines = [line.split("\t", 1) for line in whole.read_text(encoding="utf-8").splitlines() if "\t" in line][round(settle * 60):]
        trace.write_text("l port\n" + "".join("{:.4f}\t{}\n".format(index / 60, line[1]) for index, line in enumerate(lines)), encoding="utf-8")
        done = subprocess.run([sys.executable, ROOT / "tools/compare_traces.py", original, trace] + limits, capture_output=True, text=True)
        same, report = done.returncode == 0, (done.stdout + done.stderr).strip()
        if watch.exists():
            objects_same, objects_report = compare_objects(scene, things, round(settle * 60), options.keep)
            same, report = same and objects_same, report + "\n" + objects_report
        return same, report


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
