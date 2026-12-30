#!/usr/bin/env python3
"""Packages Vexxed Level Editor like the Explorer, with the game beside it for "Play from here"."""
import sys
from pathlib import Path

from package_explorer import Program, main
from package_game import copy_ffmpeg_notices, copy_homebrew_licenses, copy_licenses, copy_system_licenses


def write_notices(build_dir: Path, folder: Path, libraries: Path | None) -> None:
    """The game is in the package, so it needs all that the package of the game has."""
    licenses = folder / "licenses"
    copy_licenses(build_dir, licenses)
    copy_ffmpeg_notices(folder / "FFmpeg")
    if libraries and libraries.name == "Frameworks":
        copy_homebrew_licenses(libraries.parent.parent, licenses)
    elif libraries:
        copy_system_licenses(libraries, licenses)


EDITOR = Program("Vexxed Level Editor", "vexxed-editor", ("vexxed",), write_notices)

if __name__ == "__main__":
    sys.exit(main(EDITOR))
