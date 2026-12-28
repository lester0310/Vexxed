#!/usr/bin/env python3
"""Captures and compares deterministic 24-bit BMP screenshots across fixed scenes.

Examples:
  python3 tools/check_scenes.py --mode repeat --scene first_level
  python3 tools/check_scenes.py --mode record
  python3 tools/check_scenes.py --mode compare --tolerance 0
"""
import argparse
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

SCENES = {
    "main_menu": ["--menu", "data/levels/frontend/memorycard/mainmenu/mainmenu.atr", "--time", "1.0"],
    "first_level": ["--level", "data/levels/world1/split/ac1/ac1.atr", "--time", "1.0", "--turn", "0"],
    "dragonsreach": ["--level", "data/levels/world2/final/dragonsreach/dragonsreach.atr", "--time", "1.0", "--turn", "0"],
    "hub": ["--level", "data/levels/world4/gate_beta/gate_beta.atr", "--time", "1.0", "--turn", "0"],
    "night_sky": ["--level", "data/levels/world1/split/ac1/ac1.atr", "--hour", "22", "--time", "1.0", "--turn", "0"],
}


def read_bmp(path):
    """Reads an uncompressed 24-bit BMP written by src/video/screenshot.cpp.

    Returns (width, height, rgb_bytes) in top-to-bottom RGB order.
    """
    data = Path(path).read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise ValueError(f"{path}: not a BMP file")
    pixel_offset = struct.unpack_from("<I", data, 10)[0]
    header_size, width, height, planes, bpp, compression = struct.unpack_from("<IiiHHI", data, 14)
    if header_size < 40 or planes != 1 or bpp != 24 or compression != 0:
        raise ValueError(f"{path}: unsupported BMP format (bpp={bpp}, compression={compression})")
    if width <= 0 or height == 0:
        raise ValueError(f"{path}: invalid BMP dimensions ({width}x{height})")
    top_down = height < 0
    abs_height = abs(height)
    stride = (width * 3 + 3) & ~3
    if pixel_offset + stride * abs_height > len(data):
        raise ValueError(f"{path}: truncated BMP pixel data")

    rgb = bytearray(width * abs_height * 3)
    for out_y in range(abs_height):
        src_y = out_y if top_down else (abs_height - 1 - out_y)
        src_row = pixel_offset + src_y * stride
        dst_row = out_y * width * 3
        for x in range(width):
            b, g, r = data[src_row + x * 3 : src_row + x * 3 + 3]
            dst = dst_row + x * 3
            rgb[dst] = r
            rgb[dst + 1] = g
            rgb[dst + 2] = b
    return width, abs_height, bytes(rgb)


def write_bmp(path, width, height, rgb):
    """Writes a bottom-up uncompressed 24-bit BMP (matching src/video/screenshot.cpp)."""
    stride = (width * 3 + 3) & ~3
    header = bytearray(54)
    header[:2] = b"BM"
    struct.pack_into("<I", header, 2, 54 + stride * height)
    struct.pack_into("<I", header, 10, 54)
    struct.pack_into("<I", header, 14, 40)
    struct.pack_into("<i", header, 18, width)
    struct.pack_into("<i", header, 22, height)
    struct.pack_into("<H", header, 26, 1)
    struct.pack_into("<H", header, 28, 24)
    struct.pack_into("<I", header, 34, stride * height)
    pad = b"\x00" * (stride - width * 3)
    rows = bytearray()
    for y in range(height - 1, -1, -1):
        start = y * width * 3
        for x in range(width):
            r, g, b = rgb[start + x * 3 : start + x * 3 + 3]
            rows.extend((b, g, r))
        rows.extend(pad)
    Path(path).write_bytes(bytes(header) + bytes(rows))


def compare_bmps(path_a, path_b, tolerance=0, diff_path=None):
    """Compares two 24-bit BMP files.

    Returns (ok, summary_dict). Writes an amplified diff BMP to diff_path on mismatch if requested.
    """
    a_bytes = Path(path_a).read_bytes()
    b_bytes = Path(path_b).read_bytes()
    if tolerance == 0 and a_bytes == b_bytes:
        return True, {"exact": True, "max_diff": 0, "diff_pixels": 0, "total_pixels": 0}

    wa, ha, pa = read_bmp(path_a)
    wb, hb, pb = read_bmp(path_b)
    if (wa, ha) != (wb, hb):
        return False, {"exact": False, "size_mismatch": ((wa, ha), (wb, hb)), "max_diff": 255, "diff_pixels": wa * ha, "total_pixels": wa * ha}

    total_pixels = wa * ha
    max_diff = 0
    diff_pixels = 0
    diff_rgb = bytearray(len(pa)) if diff_path is not None else None
    for i in range(0, len(pa), 3):
        dr = abs(pa[i] - pb[i])
        dg = abs(pa[i + 1] - pb[i + 1])
        db = abs(pa[i + 2] - pb[i + 2])
        px_max = max(dr, dg, db)
        if px_max > max_diff:
            max_diff = px_max
        if px_max > tolerance:
            diff_pixels += 1
        if diff_rgb is not None:
            diff_rgb[i] = min(255, dr * 8)
            diff_rgb[i + 1] = min(255, dg * 8)
            diff_rgb[i + 2] = min(255, db * 8)

    ok = diff_pixels == 0
    if not ok and diff_path is not None and diff_rgb is not None:
        write_bmp(diff_path, wa, ha, bytes(diff_rgb))
    return ok, {"exact": max_diff == 0, "max_diff": max_diff, "diff_pixels": diff_pixels, "total_pixels": total_pixels}


def capture(exe, disc, scene_args, out_path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    if out_path.exists():
        out_path.unlink()
    cmd = [str(exe), str(disc), "--no-mods", "--window", "640,480", "--silent", "--headless", "--screenshot", str(out_path), *scene_args]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0 or not out_path.exists():
        raise RuntimeError(f"Command failed ({result.returncode}): {' '.join(cmd)}\n{result.stderr.strip()}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=["repeat", "record", "compare"], required=True)
    parser.add_argument("--exe", type=Path, default=ROOT / "build" / "release" / "vexxed")
    parser.add_argument("--disc", type=Path, default=ROOT / "orig" / "rom.rvz")
    parser.add_argument("--baseline", type=Path, default=ROOT / "build" / "scene_baseline")
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "scene_check")
    parser.add_argument("--scene", action="append", choices=sorted(SCENES), help="run only named scene(s)")
    parser.add_argument("--tolerance", type=int, default=0, help="max allowed per-channel pixel diff (0..255)")
    args = parser.parse_args(argv)

    if not 0 <= args.tolerance <= 255:
        parser.error("--tolerance must be between 0 and 255")
    if not args.exe.exists():
        print(f"ERROR: executable not found: {args.exe}", file=sys.stderr)
        return 1
    if not args.disc.exists():
        print(f"ERROR: disc image not found: {args.disc}", file=sys.stderr)
        return 1

    names = args.scene if args.scene else list(SCENES)
    failures = 0

    for name in names:
        scene_args = SCENES[name]
        try:
            if args.mode == "record":
                target = args.baseline / f"{name}.bmp"
                capture(args.exe, args.disc, scene_args, target)
                print(f"RECORD  {name}: {target}")
            elif args.mode == "repeat":
                first = args.out / f"{name}_run1.bmp"
                second = args.out / f"{name}_run2.bmp"
                capture(args.exe, args.disc, scene_args, first)
                capture(args.exe, args.disc, scene_args, second)
                diff = args.out / f"{name}_diff.bmp"
                ok, info = compare_bmps(first, second, args.tolerance, diff)
                status = "PASS" if ok else "FAIL"
                if not ok:
                    failures += 1
                print(f"{status:7s} {name}: max_diff={info['max_diff']} diff_pixels={info['diff_pixels']}")
            elif args.mode == "compare":
                base = args.baseline / f"{name}.bmp"
                if not base.exists():
                    print(f"FAIL    {name}: missing baseline {base}")
                    failures += 1
                    continue
                actual = args.out / f"{name}.bmp"
                capture(args.exe, args.disc, scene_args, actual)
                diff = args.out / f"{name}_diff.bmp"
                if diff.exists():
                    diff.unlink()
                ok, info = compare_bmps(base, actual, args.tolerance, diff)
                status = "PASS" if ok else "FAIL"
                if not ok:
                    failures += 1
                    extra = f" diff={diff}" if diff.exists() else ""
                    if "size_mismatch" in info:
                        print(f"{status:7s} {name}: size mismatch {info['size_mismatch']}")
                    else:
                        print(f"{status:7s} {name}: max_diff={info['max_diff']} diff_pixels={info['diff_pixels']}/{info['total_pixels']}{extra}")
                else:
                    note = "exact" if info["exact"] else f"max_diff={info['max_diff']} <= {args.tolerance}"
                    print(f"{status:7s} {name}: {note}")
        except RuntimeError as exc:
            failures += 1
            print(f"ERROR   {name}: {exc}", file=sys.stderr)

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
