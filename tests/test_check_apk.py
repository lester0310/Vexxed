"""Tests of tools/check_apk.py, with an app made here."""

import io
import struct
import sys
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import check_apk  # noqa: E402


def library(alignment: int) -> bytes:
    header = bytearray(64)
    struct.pack_into("<Q", header, 32, 64)
    struct.pack_into("<HH", header, 54, 56, 1)
    part = bytearray(56)
    struct.pack_into("<I", part, 0, 1)
    struct.pack_into("<Q", part, 48, alignment)
    return bytes(header + part)


def app(changes=None) -> io.BytesIO:
    files = {check_apk.LIBRARY: library(0x4000), "classes.dex": check_apk.CLASSES[0], "classes2.dex": check_apk.CLASSES[1]}
    files.update({f"assets/licenses/{name}": b"x" for name in check_apk.LICENSES})
    files.update(changes or {})
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as apk:
        for name, data in files.items():
            if data is not None:
                apk.writestr(name, data)
    return out


class CheckApk(unittest.TestCase):
    def test_complete(self):
        self.assertEqual(check_apk.problems(app()), [])

    def test_problems(self):
        for changes, words in (
            ({check_apk.LIBRARY: library(0x1000)}, "16 KB"),
            ({"lib/x86_64/libvexxed.so": b""}, "libraries"),
            ({"classes2.dex": None}, "SDLActivity"),
            ({"assets/licenses/dawn-LICENSE": None}, "dawn"),
            ({"assets/licenses/ffmpeg-COPYING.LGPLv2.1": None}, "ffmpeg"),
            ({"assets/Open-n.xmv": b""}, "file of the game"),
            ({"assets/supertree0.tre": b""}, "file of the game"),
        ):
            found = check_apk.problems(app(changes))
            self.assertEqual(len(found), 1, found)
            self.assertIn(words, found[0])


if __name__ == "__main__":
    unittest.main()
