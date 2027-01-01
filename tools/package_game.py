#!/usr/bin/env python3
"""Packages Vexxed for the system that it runs on: a .dmg for macOS, a .zip for Windows, an .AppImage for Linux.

Build first (and tools/build_ffmpeg.sh before that, for the movies of the PlayStation 2 and Xbox). The macOS app runs on the version
of macOS that built it or newer, because the libraries of Homebrew that it takes along are built for that computer. The AppImage
needs a C library at least as new as that of the computer that built it.
"""
import argparse
import os
import platform
import plistlib
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

from package_explorer import (ICONS, ROOT, appimage_arch, arch_name, bundle_linux_libs, bundle_macos_dylibs,
                              find_vc_redist_dlls)

FFMPEG = ROOT / "build" / "ffmpeg"
OWN_LICENSES = ROOT / "assets" / "licenses"  # of libraries that come to the build without their license file
PREBUILT = ("dawn", "nod")
HOMEBREW_OPT = Path("/opt/homebrew/opt")
HOMEBREW_PACKAGES = {
    "libSDL3": "sdl3",
    "libbrotlicommon": "brotli",
    "libbrotlidec": "brotli",
    "libbrotlienc": "brotli",
    "libfmt": "fmt",
    "libfreetype": "freetype",
    "libpng16": "libpng",
    "libzstd": "zstd",
}


def license_files(folder: Path) -> list[Path]:
    return sorted(f for f in folder.iterdir() if f.is_file() and f.name.upper().startswith(("LICENSE", "COPYING", "NOTICE")))


def copy_licenses(build_dir: Path, folder: Path) -> None:
    """The license files of Vexxed, of Aurora and of the libraries that the build downloaded."""
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "LICENSE", folder / "vexxed-LICENSE")
    missing = []
    sources = {"aurora": ROOT / "extern" / "aurora"}
    sources.update((d.name.removesuffix("-src"), d) for d in sorted((build_dir / "_deps").glob("*-src")))
    for name, source in sources.items():
        files = license_files(source)
        for file in files:
            shutil.copy2(file, folder / f"{name}-{file.name}")
        if not files and not name.endswith("_prebuilt"):
            missing.append(name)
    own = sorted(OWN_LICENSES.glob("*")) if OWN_LICENSES.is_dir() else []
    for file in own:
        shutil.copy2(file, folder / file.name)
    missing += [name for name in PREBUILT if not any(file.name.startswith(name) for file in own)]
    if missing:
        print(f"WARNING: no license file for {', '.join(missing)}. Add them to assets/licenses before giving this out.",
              file=sys.stderr)


def copy_homebrew_licenses(app: Path, folder: Path) -> None:
    packages = set()
    for library in sorted((app / "Contents" / "Frameworks").glob("*.dylib")):
        short = library.name.split(".")[0]
        if short == "libnod":  # not from Homebrew: see PREBUILT
            continue
        package = "abseil" if short.startswith("libabsl") else HOMEBREW_PACKAGES.get(short)
        if not package:
            raise RuntimeError(f"No license is known for {library.name}: add it to tools/package_game.py")
        packages.add(package)
    for package in sorted(packages):
        for file in license_files((HOMEBREW_OPT / package).resolve()):
            shutil.copy2(file, folder / f"{package}-{file.name}")


def copy_system_licenses(libraries: Path, folder: Path) -> None:
    """Of the libraries of the Linux computer that went into the AppImage."""
    for library in sorted(libraries.glob("*")):
        found = subprocess.run(["dpkg", "-S", f"*/{library.name}"], capture_output=True, text=True) if shutil.which("dpkg") else None
        package = found.stdout.split(":")[0] if found and found.returncode == 0 else ""
        text = Path("/usr/share/doc") / package / "copyright"
        if package and text.is_file():
            shutil.copy2(text, folder / f"{package}-copyright")
        else:
            print(f"WARNING: no license file for {library.name}", file=sys.stderr)


def copy_ffmpeg_notices(folder: Path) -> None:
    """What the LGPL asks for, next to the program: see docs/notes/ffmpeg.md."""
    sources = list(FFMPEG.glob("ffmpeg-*.tar.xz"))
    if not sources:
        return
    folder.mkdir(parents=True)
    shutil.copy2(FFMPEG / "COPYING.LGPLv2.1", folder)
    shutil.copy2(sources[0], folder)
    shutil.copy2(ROOT / "tools" / "build_ffmpeg.sh", folder)
    (folder / "README.txt").write_text(
        "Vexxed uses parts of FFmpeg (https://ffmpeg.org), under the LGPL 2.1. Here are its license, the source that was\n"
        "used and the script that built it. The source of Vexxed is at https://github.com/lester0310/Vexxed\n")


def package_macos(build_dir: Path, out_dir: Path, stage: Path, version: str) -> Path:
    number = version.split("-")[0]  # macOS takes numbers only
    dmg_stage = stage / "dmg"
    app = dmg_stage / "Vexxed.app"
    macos = app / "Contents" / "MacOS"
    resources = app / "Contents" / "Resources"
    macos.mkdir(parents=True)
    resources.mkdir()
    bundled = macos / "vexxed"
    shutil.copy2(build_dir / "vexxed", bundled)
    shutil.copy2(ICONS / "vexxed.icns", resources / "vexxed.icns")
    with (app / "Contents" / "Info.plist").open("wb") as handle:
        plistlib.dump({
            "CFBundleDisplayName": "Vexxed",
            "CFBundleExecutable": "vexxed",
            "CFBundleIconFile": "vexxed.icns",
            "CFBundleIdentifier": "app.vexxed.game",
            "CFBundleInfoDictionaryVersion": "6.0",
            "CFBundleName": "Vexxed",
            "CFBundlePackageType": "APPL",
            "CFBundleShortVersionString": number,
            "CFBundleVersion": number,
            "LSApplicationCategoryType": "public.app-category.games",
            "LSMinimumSystemVersion": platform.mac_ver()[0].split(".")[0] + ".0",
            "NSHighResolutionCapable": True,
        }, handle)
    bundle_macos_dylibs(app, bundled)
    copy_licenses(build_dir, resources / "licenses")
    copy_homebrew_licenses(app, resources / "licenses")
    copy_ffmpeg_notices(dmg_stage / "FFmpeg")
    subprocess.check_call(["codesign", "--force", "--deep", "--sign", "-", str(app)])
    os.symlink("/Applications", dmg_stage / "Applications")
    dmg = out_dir / f"Vexxed-{version}-macOS-{arch_name()}.dmg"
    dmg.unlink(missing_ok=True)
    subprocess.check_call(["hdiutil", "create", "-volname", "Vexxed", "-srcfolder", str(dmg_stage), "-ov", "-format", "UDZO",
                           str(dmg)])
    copy = out_dir / "Vexxed.app"  # to start it without opening the .dmg
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(app, copy, symlinks=True)
    return dmg


def package_windows(build_dir: Path, out_dir: Path, stage: Path, version: str) -> Path:
    folder = stage / "Vexxed"
    folder.mkdir()
    shutil.copy2(build_dir / "vexxed.exe", folder)
    for dll in [*find_vc_redist_dlls(), *sorted(build_dir.glob("*.dll"))]:  # those of the build win
        shutil.copy2(dll, folder / dll.name)
    copy_licenses(build_dir, folder / "licenses")
    copy_ffmpeg_notices(folder / "FFmpeg")
    path = out_dir / f"Vexxed-{version}-Windows-{arch_name()}.zip"
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for file in sorted(folder.rglob("*")):
            if file.is_file():
                archive.write(file, file.relative_to(stage))
    return path


def write_linux_launcher(appdir: Path) -> None:
    share = appdir / "usr" / "share"
    (share / "applications").mkdir(parents=True)
    for target in (appdir, share / "applications"):
        shutil.copy2(ICONS / "vexxed.desktop", target / "vexxed.desktop")
    icons = share / "icons" / "hicolor" / "512x512" / "apps"
    icons.mkdir(parents=True)
    for target in (appdir / "vexxed.png", appdir / ".DirIcon", icons / "vexxed.png"):
        shutil.copy2(ICONS / "vexxed-macos.png", target)
    shutil.copy2(ROOT / "tools" / "appimage_desktop.py", share / "appimage_desktop.py")
    apprun = appdir / "AppRun"
    apprun.write_text(
        "#!/bin/sh\n"
        'HERE="$(dirname "$(readlink -f "$0")")"\n'
        'case "${1:-}" in\n'
        '  --install-desktop|--uninstall-desktop)\n'
        '    command -v python3 >/dev/null || { echo "Desktop integration requires Python 3." >&2; exit 1; }\n'
        '    exec python3 -I -S "$HERE/usr/share/appimage_desktop.py" "$@" ;;\n'
        'esac\n'
        'export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
        'exec "$HERE/usr/bin/vexxed" "$@"\n')
    os.chmod(apprun, 0o755)


def package_linux(build_dir: Path, out_dir: Path, stage: Path, version: str, appimagetool: str | None) -> Path:
    tool = appimagetool or shutil.which("appimagetool")
    if not tool:
        raise FileNotFoundError("Missing appimagetool: give its path with --appimagetool")
    appdir = stage / "AppDir"
    share = appdir / "usr" / "share"
    bundled = appdir / "usr" / "bin" / "vexxed"
    bundled.parent.mkdir(parents=True)
    shutil.copy2(build_dir / "vexxed", bundled)
    os.chmod(bundled, 0o755)
    libraries = appdir / "usr" / "lib"
    bundle_linux_libs(bundled, libraries)
    copy_licenses(build_dir, share / "licenses")
    copy_system_licenses(libraries, share / "licenses")
    copy_ffmpeg_notices(share / "FFmpeg")
    write_linux_launcher(appdir)
    path = out_dir / f"Vexxed-{version}-Linux-{appimage_arch()}.AppImage"
    path.unlink(missing_ok=True)
    subprocess.check_call([tool, str(appdir), str(path)],
                          env=os.environ | {"ARCH": appimage_arch(), "APPIMAGE_EXTRACT_AND_RUN": "1"})
    os.chmod(path, 0o755)
    return path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "release")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "build" / "packages")
    parser.add_argument("--version", default="0.1.0")
    parser.add_argument("--appimagetool", default=None, help="path of appimagetool, on Linux")
    args = parser.parse_args()
    system = platform.system()
    if system not in ("Darwin", "Windows", "Linux"):
        raise RuntimeError(f"Unsupported system: {system}")
    exe = args.build_dir / ("vexxed.exe" if system == "Windows" else "vexxed")
    if not exe.is_file():
        raise FileNotFoundError(f"Missing binary: {exe}")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        where = (args.build_dir, args.out_dir, Path(tmp), args.version)
        if system == "Darwin":
            print(package_macos(*where))
        elif system == "Windows":
            print(package_windows(*where))
        else:
            print(package_linux(*where, args.appimagetool))
    return 0


if __name__ == "__main__":
    sys.exit(main())
