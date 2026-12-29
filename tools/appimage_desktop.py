"""Optional per-user desktop integration, invoked from the mounted AppImage's AppRun."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

APPDIR = Path(__file__).resolve().parents[2]  # usr/share/appimage_desktop.py
MARKER = "X-Vexxed-AppImage=true"


def desktop_exec(image):
    # The desktop entry parser unescapes strings before parsing Exec arguments.
    path = str(image)
    if any(c in path for c in "\n\r\t="):
        raise ValueError("Move the AppImage to a path without tabs, line breaks or '=' first.")
    quoted = "".join("\\" + c if c in '\\"$`' else c for c in path)
    return '"' + quoted.replace("\\", "\\\\").replace("%", "%%") + '"'


def file_icon(image, icon, install):
    """GNOME Files stores a custom icon URI on the file, separately from the launcher."""
    if not shutil.which("gio"):
        print("Skipping the file manager icon (gio is unavailable).", file=sys.stderr)
        return
    key = "metadata::custom-icon"
    try:
        info = subprocess.run(["gio", "info", "-a", key, str(image)], check=True,
                              stdout=subprocess.PIPE, text=True)
        current = next((line.strip().split(": ", 1)[1] for line in info.stdout.splitlines()
                        if line.strip().startswith(key + ": ")), None)
        if install and not current:
            subprocess.run(["gio", "set", str(image), key, icon.as_uri()], check=True)
        elif not install and current == icon.as_uri():
            subprocess.run(["gio", "set", "-t", "unset", str(image), key], check=True)
    except (OSError, subprocess.CalledProcessError, UnicodeError):
        print("Could not update the file manager icon. Check desktop metadata support.", file=sys.stderr)


def refresh_icon_cache(hicolor):
    """Rebuild icon-theme.cache when present so GTK/GNOME sees the added or removed icon."""
    if not (hicolor / "icon-theme.cache").is_file():
        return
    tool = shutil.which("gtk-update-icon-cache")
    if not tool:
        print("Skipping icon cache refresh (gtk-update-icon-cache is unavailable).", file=sys.stderr)
        return
    try:
        subprocess.run([tool, "-f", "-t", str(hicolor)], check=True, stdout=subprocess.DEVNULL)
    except (OSError, subprocess.CalledProcessError):
        print("Could not refresh the icon cache. Re-login or run gtk-update-icon-cache.", file=sys.stderr)


def write_file(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as staging:
        tmp = Path(staging) / path.name
        tmp.write_bytes(content)
        tmp.replace(path)


def integrate(image, install):
    data = Path(os.environ.get("XDG_DATA_HOME", ""))
    if not data.is_absolute():
        data = Path.home() / ".local/share"
    launcher = data / "applications/vexxed.desktop"
    hicolor = data / "icons/hicolor"
    icon = hicolor / "512x512/apps/vexxed.png"
    if launcher.is_symlink() or (launcher.exists() and not launcher.is_file()):
        raise ValueError(f"Leaving an existing launcher untouched: {launcher}")
    previous = launcher.read_text(encoding="utf-8").splitlines() if launcher.exists() else []
    if launcher.exists() and MARKER not in previous:
        raise ValueError(f"Leaving an existing launcher untouched: {launcher}")
    command = "Exec=" + desktop_exec(image)
    png = (APPDIR / "vexxed.png").read_bytes()
    if install:
        if icon.is_symlink() or (icon.exists() and (not previous or not icon.is_file() or icon.read_bytes() != png)):
            raise ValueError(f"Leaving an existing icon untouched: {icon}")
        template = (APPDIR / "vexxed.desktop").read_text(encoding="utf-8")
        entry = template.replace("Exec=vexxed\n", command + "\n")
        write_file(icon, png)
        write_file(launcher, (entry.rstrip() + "\n" + MARKER + "\n").encode("utf-8"))
        refresh_icon_cache(hicolor)
        file_icon(image, icon, True)
        print(f"Installed {launcher} for {image}")
    elif previous:
        if command not in previous:
            raise ValueError("The desktop launcher points to another AppImage. Leaving it in place.")
        file_icon(image, icon, False)
        launcher.unlink()
        if not icon.is_symlink() and icon.is_file() and icon.read_bytes() == png:
            icon.unlink()
            refresh_icon_cache(hicolor)
        print(f"Removed {launcher}")


if __name__ == "__main__":
    if sys.argv[1:] not in (["--install-desktop"], ["--uninstall-desktop"]):
        sys.exit("Usage: Vexxed.AppImage --install-desktop | --uninstall-desktop")
    image = Path(os.environ.get("APPIMAGE", ""))
    if not image.is_absolute() or not image.is_file():
        sys.exit("Run this command from the Vexxed AppImage.")
    try:
        integrate(image, sys.argv[1] == "--install-desktop")
    except (OSError, ValueError) as error:
        sys.exit(f"Desktop integration failed: {error}")
