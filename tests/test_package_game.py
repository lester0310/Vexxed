"""Check macOS license collection without requiring Homebrew on the test machine."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import package_game  # noqa: E402


class HomebrewLicenseTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.app = Path(temp.name) / "Vexxed.app"
        self.frameworks = self.app / "Contents" / "Frameworks"
        self.frameworks.mkdir(parents=True)
        self.licenses = self.app / "Contents" / "Resources" / "licenses"
        self.licenses.mkdir(parents=True)

    def test_freetype_and_brotli_dependencies(self):
        for name in ("libfreetype.6.dylib", "libbrotlicommon.1.dylib", "libbrotlidec.1.dylib"):
            (self.frameworks / name).touch()
        opt = self.app.parent / "opt"
        for package, filename in (("brotli", "LICENSE"), ("freetype", "LICENSE.TXT")):
            (opt / package).mkdir(parents=True)
            (opt / package / filename).write_text(package)

        with patch.object(package_game, "HOMEBREW_OPT", opt):
            package_game.copy_homebrew_licenses(self.app, self.licenses)

        self.assertEqual((self.licenses / "brotli-LICENSE").read_text(), "brotli")
        self.assertEqual((self.licenses / "freetype-LICENSE.TXT").read_text(), "freetype")

    def test_unknown_library_still_fails(self):
        (self.frameworks / "libunknown.1.dylib").touch()
        with self.assertRaisesRegex(RuntimeError, "No license is known for libunknown"):
            package_game.copy_homebrew_licenses(self.app, self.licenses)
