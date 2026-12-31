#!/usr/bin/env python3
"""Checks that an Android app holds what it needs, and nothing of the game.

    python3 tools/check_apk.py FILE.apk
"""

import struct
import sys
import zipfile

LIBRARY = "lib/arm64-v8a/libvexxed.so"
CLASSES = (b"Ldev/vexxed/VexxedActivity;", b"Lorg/libsdl/app/SDLActivity;")
LICENSES = ("vexxed-LICENSE", "aurora-LICENSE", "dawn-LICENSE", "sdl-LICENSE.txt", "ffmpeg-COPYING.LGPLv2.1")
GAME_FILES = (".tre", ".thp", ".iso", ".rvz", ".gcm", ".dol", ".bin", ".wmv", ".xmv", ".pss")
LARGE_PAGE = 0x4000  # newer phones have pages of 16 KB, and load only libraries that fit them


def smallest_alignment(library: bytes) -> int:
    """Of the parts of a 64-bit ELF file that are loaded."""
    start, = struct.unpack_from("<Q", library, 32)
    size, count = struct.unpack_from("<HH", library, 54)
    headers = [start + i * size for i in range(count)]
    return min((struct.unpack_from("<Q", library, at + 48)[0] for at in headers if struct.unpack_from("<I", library, at)[0] == 1), default=0)


def problems(path) -> list[str]:
    found = []
    with zipfile.ZipFile(path) as apk:
        names = apk.namelist()
        libraries = [name for name in names if name.startswith("lib/")]
        if libraries != [LIBRARY]:
            found.append(f"the libraries are {libraries}, and not only {LIBRARY}")
        elif smallest_alignment(apk.read(LIBRARY)) < LARGE_PAGE:
            found.append(f"{LIBRARY} does not fit pages of 16 KB")
        code = b"".join(apk.read(name) for name in names if name.endswith(".dex"))
        found += [f"the class {name.decode()} is missing" for name in CLASSES if name not in code]
        found += [f"the license {name} is missing" for name in LICENSES if f"assets/licenses/{name}" not in names]
        found += [f"{name} looks like a file of the game" for name in names if name.lower().endswith(GAME_FILES)]
    return found


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    found = problems(sys.argv[1])
    for problem in found:
        print(f"ERROR: {problem}", file=sys.stderr)
    if not found:
        print("The app is complete.")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
