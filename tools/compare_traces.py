#!/usr/bin/env python3
"""Compare what Vexx does in the original game and in the port: two traces of the same scene, frame by frame.

    python3 tools/compare_traces.py original.tsv port.tsv

The port writes its trace with --trace (src/app/state_trace.hpp), tools/record_original.py writes that of the original game in
Dolphin. The exit code is 1 if they part. See docs/notes/compare.md.
"""
import argparse
import math
import sys

FIELDS = ("time", "x", "y", "z", "vx", "vy", "vz", "yaw", "lean", "view", "health", "ground", "mode")

# The port has one mode where the original has several, and no link asks for the difference (src/player/vexx_modes.cpp).
SAME_MODE = {"sneak": "run", "walk": "run", "jog": "run"}
# The two do not need the same time for a frame (the original measures it), so frames are matched by their time.


def read(path):
    """The frames of the last level in the file."""
    frames = []
    with open(path, encoding="utf-8") as file:
        for number, line in enumerate(file, 1):
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            if line.startswith("l "):
                frames = []
                continue
            parts = line.split("\t")
            if len(parts) != len(FIELDS):
                sys.exit("ERROR: {}:{} has {} values, not {}".format(path, number, len(parts), len(FIELDS)))
            frame = dict(zip(FIELDS, [float(part) for part in parts[:-1]] + [SAME_MODE.get(parts[-1], parts[-1])]))
            frames.append(frame)
    if not frames:
        sys.exit("ERROR: {} has no frames".format(path))
    return frames


def modes(frames):
    """Each mode with the time at which it begins, in order."""
    out = []
    for frame in frames:
        if not out or out[-1][0] != frame["mode"]:
            out.append((frame["mode"], frame["time"]))
    return out


def at_times(frames, times):
    """For each time, the frame that is nearest to it."""
    out, index = [], 0
    for time in times:
        while index + 1 < len(frames) and abs(frames[index + 1]["time"] - time) <= abs(frames[index]["time"] - time):
            index += 1
        out.append(frames[index])
    return out


def turn(a, b):
    return abs(math.remainder(a - b, 2 * math.pi))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("original")
    parser.add_argument("port")
    parser.add_argument("--place", default=0.25, type=float, help="how far apart he may be, in meters, besides the way of one frame (default %(default)s)")
    parser.add_argument("--speed", default=math.inf, type=float,
                        help="how much his speed may differ, in m/s; without it, speed is only reported: that of the original is 0 while an animation moves him")
    parser.add_argument("--angle", default=0.2, type=float, help="how much his angles may differ, in radians (default %(default)s)")
    parser.add_argument("--late", default=0.06, type=float, help="how many seconds a change may be early or late; a shorter difference does not count (default %(default)s)")
    parser.add_argument("--shift", default=0.0, type=float, help="seconds to leave out at the start of the original, if it begins earlier")
    parser.add_argument("--until", default=math.inf, type=float, help="compare only so many seconds")
    parser.add_argument("--no-place", action="store_true", help="compare only the modes and the health")
    options = parser.parse_args()

    original, port = read(options.original), read(options.port)
    original = [dict(frame, time=frame["time"] - options.shift) for frame in original if frame["time"] >= options.shift]
    end = min(original[-1]["time"], port[-1]["time"], options.until)
    original = [frame for frame in original if frame["time"] <= end]
    port = [frame for frame in port if frame["time"] <= end]
    count = len(original)
    problems = []  # (time, text)

    # The order of the modes, and when each begins
    a, b = modes(original), modes(port)
    # The scene may begin with the end of what he did before.
    a, b = (names[1:] if len(names) > 1 and names[1][1] < options.late else names for names in (a, b))
    for index in range(max(len(a), len(b))):
        if index >= len(a) or index >= len(b):
            more, name = (a, "original") if index < len(a) else (b, "port")
            problems.append((more[index][1], "only the {} goes on to '{}'".format(name, more[index][0])))
            break
        if a[index][0] != b[index][0]:
            problems.append((a[index][1], "the original changes to '{}', the port ({:.2f} s) to '{}'".format(a[index][0], b[index][1], b[index][0])))
            break
        if abs(a[index][1] - b[index][1]) > options.late:
            problems.append((a[index][1], "'{}' begins here in the original and at {:.2f} s in the port".format(a[index][0], b[index][1])))

    port = at_times(port, [frame["time"] for frame in original])

    # The first frame from which each value is too far away for longer than a change may be late
    def first(name, far, limit):
        worst, begin = 0.0, None
        for index in range(count):
            distance = far(original[index], port[index])
            if distance <= limit:
                worst, begin = max(worst, distance), None
                continue
            begin = index if begin is None else begin
            if original[index]["time"] - original[begin]["time"] > options.late:
                distance = far(original[begin], port[begin])
                problems.append((original[begin]["time"], "{} differs by {:.3f} (allowed {})".format(name, distance, limit)))
                return max(worst, distance)
        return worst

    def apart(o, p):
        """In a fast fall, one frame earlier or later is already far."""
        way = min(math.hypot(o["vx"], o["vy"], o["vz"]), math.hypot(p["vx"], p["vy"], p["vz"])) / 60
        return max(math.dist([o["x"], o["y"], o["z"]], [p["x"], p["y"], p["z"]]) - way, 0)

    report = [("health", first("health", lambda o, p: abs(o["health"] - p["health"]), 0.01))]
    if not options.no_place:
        report.append(("place", first("place", apart, options.place)))
        report.append(("speed", first("speed", lambda o, p: math.dist([o["vx"], o["vy"], o["vz"]], [p["vx"], p["vy"], p["vz"]]), options.speed)))
        report.append(("yaw", first("yaw", lambda o, p: turn(o["yaw"], p["yaw"]), options.angle)))
        report.append(("lean", first("lean", lambda o, p: turn(o["lean"], p["lean"]), options.angle)))

    # Only the picture depends on it: the port gets the angles of the original for the stick (compare_scene.py).
    views = [turn(o["view"], p["view"]) for o, p in zip(original, port)]

    print("{:.2f} seconds compared, {} frames of the original".format(end, count))
    print("Modes of the original: " + " > ".join("{}@{:.2f}".format(name, time) for name, time in a))
    print("Modes of the port:     " + " > ".join("{}@{:.2f}".format(name, time) for name, time in b))
    print("Largest difference" + (" until the first one that is too large" if problems else "") + ": " +
          ", ".join("{} {:.3f}".format(name, value) for name, value in report))
    print("The camera looks up to {:.2f} rad elsewhere (not counted)".format(max(views)))
    for time, problem in sorted(problems):
        print("DIFFERENT at {:.2f} s: {}".format(time, problem))
    if not problems:
        print("The same within the limits.")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
