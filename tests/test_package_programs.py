"""Pack the Explorer and the level editor for Windows and Linux with programs that only have a name."""
import dataclasses
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import package_editor  # noqa: E402
import package_explorer  # noqa: E402


def write_notice(build_dir: Path, folder: Path, libraries: Path | None) -> None:
    (folder / "licenses").mkdir()
    (folder / "licenses" / "one").write_text("text")


class PackageProgramsTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.build = Path(temp.name) / "build"
        self.out = Path(temp.name) / "out"
        self.build.mkdir()
        for name in ("vexxed", "vexxed-editor", "vexxed-explorer"):
            (self.build / name).write_text(name)
            (self.build / f"{name}.exe").write_text(name)
        self.editor = dataclasses.replace(package_editor.EDITOR, notices=write_notice)

    def names(self, program):
        with patch.object(package_explorer.shutil, "which", return_value=None):
            tar, = package_explorer.package_linux(program, self.build, self.out, None)
        with patch.object(package_explorer, "find_vc_redist_dlls", return_value=[]):
            packed, = package_explorer.package_windows(program, self.build, self.out)
        with tarfile.open(tar) as linux, zipfile.ZipFile(packed) as windows:
            script = linux.extractfile(f"{program.file_name}/install.sh").read().decode()
            return set(linux.getnames()), set(windows.namelist()), script

    def test_editor_has_the_game_beside_it(self):
        linux, windows, script = self.names(self.editor)
        for name in ("vexxed", "vexxed-editor", "vexxed-editor.desktop", "licenses/one"):
            self.assertIn(f"Vexxed-Level-Editor/{name}", linux)
        for name in ("vexxed.exe", "vexxed-editor.exe", "licenses/one", "LICENSE"):
            self.assertIn(f"Vexxed-Level-Editor/{name}", windows)
        self.assertIn('"$PREFIX/bin/vexxed"\n', script)
        self.assertIn('"$PREFIX/bin/vexxed-editor"\n', script)

    def test_explorer_is_alone(self):
        linux, windows, script = self.names(package_explorer.EXPLORER)
        self.assertIn("Vexxed-Explorer/vexxed-explorer", linux)
        self.assertNotIn("Vexxed-Explorer/vexxed", linux)
        self.assertEqual(windows, {"Vexxed-Explorer/vexxed-explorer.exe", "Vexxed-Explorer/LICENSE"})
        self.assertIn('"$PREFIX/share/applications/vexxed-explorer.desktop"\n', script)

    def test_a_missing_program_stops_it(self):
        (self.build / "vexxed").unlink()
        with self.assertRaisesRegex(FileNotFoundError, "vexxed"):
            package_explorer.package_linux(self.editor, self.build, self.out, None)


if __name__ == "__main__":
    unittest.main()
