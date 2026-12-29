"""Exercise the packaged AppRun without FUSE, a desktop session or a game disc."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import package_game  # noqa: E402


@unittest.skipUnless(sys.platform in ("linux", "darwin"), "AppRun uses a POSIX shell")
class AppImageDesktopTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.data = self.root / "desktop data"
        self.launcher = self.data / "applications/vexxed.desktop"
        self.icon = self.data / "icons/hicolor/512x512/apps/vexxed.png"
        self.custom = self.root / "file-icon"
        self.apprun = self.root / "AppDir/AppRun"
        self.image = self.root / 'Vexxed 100% "test" $1.AppImage'
        self.env = dict(os.environ, APPIMAGE=str(self.image), XDG_DATA_HOME=str(self.data),
                        HOME=str(self.root), PATH=str(self.root) + os.pathsep + os.environ["PATH"])

        def script(path, body):
            path.write_text("#!/bin/sh\nset -eu\n" + body)
            path.chmod(0o755)

        package_game.write_linux_launcher(self.apprun.parent)
        self.image.touch()
        binary = self.apprun.parent / "usr/bin/vexxed"
        binary.parent.mkdir()
        script(binary, 'printf "%s\\n" "$@"\n')
        script(self.root / "gio", """
case "$1" in
  info) test "$4" = "$APPIMAGE"; if test -f "$HOME/file-icon"; then
          echo "  metadata::custom-icon: $(cat "$HOME/file-icon")"; fi ;;
  set) if test "$2" = "-t"; then
         test "$3" = unset && test "$4" = "$APPIMAGE" && test "$5" = metadata::custom-icon
         rm "$HOME/file-icon"
       else
         test "$2" = "$APPIMAGE" && test "$3" = metadata::custom-icon
         printf "%s" "$4" > "$HOME/file-icon"
       fi ;;
esac
""")

    def run_app(self, *args, check=True):
        return subprocess.run([self.apprun, *args], env=self.env, text=True, capture_output=True, check=check)

    def test_portable_launch(self):
        self.assertEqual(self.run_app("my disc.rvz", "--play").stdout, "my disc.rvz\n--play\n")
        self.assertFalse(self.data.exists())
        self.assertFalse(self.custom.exists())
        self.assertEqual((self.apprun.parent / ".DirIcon").read_bytes(),
                         (package_game.ICONS / "vexxed-macos.png").read_bytes())

    def test_install_move_and_remove(self):
        self.run_app("--install-desktop")
        self.run_app("--install-desktop")
        entry = self.launcher.read_text()
        self.assertIn(r'Vexxed 100%% \\"test\\" \\$1.AppImage"', entry)
        self.assertIn("StartupWMClass=vexxed\n", entry)
        self.assertIn("Icon=vexxed\n", entry)
        self.assertEqual(self.icon.read_bytes(), (package_game.ICONS / "vexxed-macos.png").read_bytes())
        self.assertEqual(self.custom.read_text(), self.icon.as_uri())
        new_path = self.image.rename(self.root / "new location.AppImage")
        self.env["APPIMAGE"] = str(new_path)
        self.run_app("--install-desktop")
        self.assertIn(f'Exec="{new_path}"\n', self.launcher.read_text())
        self.run_app("--uninstall-desktop")
        self.run_app("--uninstall-desktop")
        self.assertFalse(self.launcher.exists() or self.icon.exists() or self.custom.exists())
        self.assertTrue(new_path.exists())

    def test_leave_unrelated_icons_and_launchers_alone(self):
        self.custom.write_text("file:///other.png")
        self.run_app("--install-desktop")
        self.run_app("--uninstall-desktop")
        self.assertEqual(self.custom.read_text(), "file:///other.png")
        self.launcher.write_text("Exec=other\n")
        for option in ("--install-desktop", "--uninstall-desktop"):
            self.assertNotEqual(self.run_app(option, check=False).returncode, 0)
            self.assertEqual(self.launcher.read_text(), "Exec=other\n")

    def test_unsupported_metadata_still_installs_launcher(self):
        (self.root / "gio").write_text("#!/bin/sh\nexit 1\n")
        result = self.run_app("--install-desktop")
        self.assertIn("file manager icon", result.stderr)
        self.assertTrue(self.launcher.is_file())
        self.assertTrue(self.icon.is_file())

    def test_only_the_registered_image_can_remove_the_launcher(self):
        self.run_app("--install-desktop")
        other = self.root / "another.AppImage"
        other.touch()
        self.env["APPIMAGE"] = str(other)
        self.assertNotEqual(self.run_app("--uninstall-desktop", check=False).returncode, 0)
        self.assertTrue(self.launcher.is_file())
        self.assertTrue(self.icon.is_file())

    def test_existing_icon_is_not_claimed(self):
        self.icon.parent.mkdir(parents=True)
        self.icon.write_bytes(b"custom icon")
        self.assertNotEqual(self.run_app("--install-desktop", check=False).returncode, 0)
        self.assertFalse(self.launcher.exists())
        self.assertEqual(self.icon.read_bytes(), b"custom icon")

    def test_default_data_home_and_existing_saves(self):
        del self.env["XDG_DATA_HOME"]
        data = self.root / ".local/share"
        save = data / "Vexxed/Vexxed/saves/game0.txt"
        save.parent.mkdir(parents=True)
        save.write_text("saved progress")
        self.run_app("--install-desktop")
        self.assertTrue((data / "applications/vexxed.desktop").exists())
        self.run_app("--uninstall-desktop")
        self.assertEqual(save.read_text(), "saved progress")

    def test_refresh_stale_icon_cache(self):
        hicolor = self.data / "icons/hicolor"
        hicolor.mkdir(parents=True)
        (hicolor / "icon-theme.cache").write_bytes(b"stale")
        log = self.root / "cache-calls"
        tool = self.root / "gtk-update-icon-cache"
        tool.write_text('#!/bin/sh\nset -eu\nprintf "%s\\n" "$*" >> "$HOME/cache-calls"\n')
        tool.chmod(0o755)
        self.run_app("--install-desktop")
        self.run_app("--uninstall-desktop")
        self.assertEqual(log.read_text().splitlines(), [f"-f -t {hicolor}", f"-f -t {hicolor}"])
