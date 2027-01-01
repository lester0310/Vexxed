"""Pack Vexxplorer and the level editor for Windows and Linux with programs that only have a name."""
import dataclasses
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path
from subprocess import CompletedProcess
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
        for name in ("vexxed", "vexxed-editor", "vexxplorer"):
            (self.build / name).write_text(name)
            (self.build / f"{name}.exe").write_text(name)
        self.editor = dataclasses.replace(package_editor.EDITOR, notices=write_notice)
        self.explorer = dataclasses.replace(package_explorer.EXPLORER, notices=write_notice)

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
        linux, windows, script = self.names(self.explorer)
        self.assertIn("Vexxplorer/vexxplorer", linux)
        self.assertNotIn("Vexxplorer/vexxed", linux)
        self.assertEqual(windows, {"Vexxplorer/vexxplorer.exe", "Vexxplorer/LICENSE", "Vexxplorer/licenses/one"})
        self.assertIn('"$PREFIX/share/applications/vexxplorer.desktop"\n', script)

    def test_a_missing_program_stops_it(self):
        (self.build / "vexxed").unlink()
        with self.assertRaisesRegex(FileNotFoundError, "vexxed"):
            package_explorer.package_linux(self.editor, self.build, self.out, None)

    def test_macos_dmg_retries_resource_busy(self):
        command = ["hdiutil", "create"]
        busy = CompletedProcess(command, 1, stderr="create failed - Resource busy")
        done = CompletedProcess(command, 0, stderr="")
        with patch.object(package_explorer.subprocess, "run", side_effect=[busy, done]) as run, \
                patch.object(package_explorer.time, "sleep") as sleep:
            package_explorer.create_dmg(command)

        self.assertEqual(run.call_count, 2)
        sleep.assert_called_once_with(2)

    def test_macos_dmg_does_not_retry_other_errors(self):
        command = ["hdiutil", "create"]
        failed = CompletedProcess(command, 1, stderr="create failed - Permission denied")
        with patch.object(package_explorer.subprocess, "run", return_value=failed) as run, \
                patch.object(package_explorer.time, "sleep") as sleep:
            with self.assertRaises(package_explorer.subprocess.CalledProcessError):
                package_explorer.create_dmg(command)

        run.assert_called_once()
        sleep.assert_not_called()


if __name__ == "__main__":
    unittest.main()
