#!/usr/bin/env python3
"""Packages Vexxed for macOS: Vexxed.app, with the libraries that it loads inside, in a .dmg.

Build first (and tools/build_ffmpeg.sh before that, for the movies of the PlayStation 2 and Xbox). The app runs on this version of
macOS or newer only, because the libraries of Homebrew that it takes along are built for the computer that installed them.
"""
import argparse
import os
import platform
import plistlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from package_explorer import ICONS, ROOT, arch_name, bundle_macos_dylibs

FFMPEG = ROOT / "build" / "ffmpeg"


def copy_licenses(app: Path, resources: Path) -> None:
    """The license files of Homebrew's libraries that are in the app."""
    folder = resources / "licenses"
    folder.mkdir()
    for library in sorted((app / "Contents" / "Frameworks").glob("*.dylib")):
        short = library.name.split(".")[0]
        package = "abseil" if short.startswith("libabsl") else {"libpng16": "libpng", "libzstd": "zstd", "libfmt": "fmt"}.get(short)
        if not package:
            raise RuntimeError(f"No license is known for {library.name}: add it to tools/package_game.py")
        files = [f for f in Path(f"/opt/homebrew/opt/{package}").resolve().iterdir() if f.name.upper().startswith(("LICENSE", "COPYING"))]
        for file in files:
            shutil.copy2(file, folder / f"{package}-{file.name}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "release")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "build" / "packages")
    parser.add_argument("--version", default="0.1.0")
    args = parser.parse_args()
    if platform.system() != "Darwin":
        raise RuntimeError("This packages for macOS only")
    exe = args.build_dir / "vexxed"
    if not exe.is_file():
        raise FileNotFoundError(f"Missing binary: {exe}")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    stem = f"Vexxed-{args.version}-macOS-{arch_name()}"

    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / "dmg"
        app = stage / "Vexxed.app"
        macos = app / "Contents" / "MacOS"
        resources = app / "Contents" / "Resources"
        macos.mkdir(parents=True)
        resources.mkdir()
        bundled = macos / "vexxed"
        shutil.copy2(exe, bundled)
        shutil.copy2(ICONS / "vexxed.icns", resources / "vexxed.icns")
        shutil.copy2(ROOT / "LICENSE", resources / "LICENSE")
        with (app / "Contents" / "Info.plist").open("wb") as handle:
            plistlib.dump({
                "CFBundleDisplayName": "Vexxed",
                "CFBundleExecutable": "vexxed",
                "CFBundleIconFile": "vexxed.icns",
                "CFBundleIdentifier": "org.vexxed.game",
                "CFBundleInfoDictionaryVersion": "6.0",
                "CFBundleName": "Vexxed",
                "CFBundlePackageType": "APPL",
                "CFBundleShortVersionString": args.version,
                "CFBundleVersion": args.version,
                "LSApplicationCategoryType": "public.app-category.games",
                "LSMinimumSystemVersion": platform.mac_ver()[0].split(".")[0] + ".0",
                "NSHighResolutionCapable": True,
            }, handle)
        bundle_macos_dylibs(app, bundled)
        copy_licenses(app, resources)

        # What the LGPL asks for, next to the app: see docs/notes/ffmpeg.md.
        sources = list(FFMPEG.glob("ffmpeg-*.tar.xz"))
        if sources:
            notices = stage / "FFmpeg"
            notices.mkdir()
            shutil.copy2(FFMPEG / "COPYING.LGPLv2.1", notices)
            shutil.copy2(sources[0], notices)
            shutil.copy2(ROOT / "tools" / "build_ffmpeg.sh", notices)
            (notices / "README.txt").write_text(
                "Vexxed uses parts of FFmpeg (https://ffmpeg.org), under the LGPL 2.1. Here are its license, the source that was\n"
                "used and the script that built it. The source of Vexxed is at https://github.com/lester0310/Vexxed\n")

        subprocess.check_call(["codesign", "--force", "--deep", "--sign", "-", str(app)])
        os.symlink("/Applications", stage / "Applications")
        dmg = args.out_dir / f"{stem}.dmg"
        dmg.unlink(missing_ok=True)
        subprocess.check_call(["hdiutil", "create", "-volname", "Vexxed", "-srcfolder", str(stage), "-ov", "-format", "UDZO", str(dmg)])
        copy = args.out_dir / "Vexxed.app"  # to start it without opening the .dmg
        shutil.rmtree(copy, ignore_errors=True)
        shutil.copytree(app, copy, symlinks=True)
    print(dmg)
    return 0


if __name__ == "__main__":
    sys.exit(main())
