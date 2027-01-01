#!/usr/bin/env python3
"""Packages Vexxplorer for macOS (.dmg/.zip), Windows (.zip), or Linux (.AppImage/.tar.gz)."""
import argparse
import os
import platform
import plistlib
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICONS = ROOT / "assets" / "icons"


@dataclass(frozen=True)
class Program:
    name: str
    binary: str
    beside: tuple[str, ...] = ()  # other programs that it starts
    # Writes the licenses and notices: the folder for them, and the one with the libraries, or None
    notices: Callable[[Path, Path, Path | None], None] | None = None

    @property
    def file_name(self) -> str:
        return self.name.replace(" ", "-")

    def binaries(self, build_dir: Path, ending: str = "") -> list[Path]:
        files = [build_dir / (name + ending) for name in (self.binary, *self.beside)]
        for file in files:
            if not file.is_file():
                raise FileNotFoundError(f"Missing binary: {file}")
        return files


def write_notices(build_dir: Path, folder: Path, libraries: Path | None) -> None:
    """The licenses of all that is in the package, as for the game."""
    from package_game import copy_ffmpeg_notices, copy_homebrew_licenses, copy_licenses, copy_system_licenses  # it imports this file

    licenses = folder / "licenses"
    copy_licenses(build_dir, licenses)
    copy_ffmpeg_notices(folder / "FFmpeg")
    if libraries and libraries.name == "Frameworks":
        copy_homebrew_licenses(libraries.parent.parent, licenses)
    elif libraries:
        copy_system_licenses(libraries, licenses)


EXPLORER = Program("Vexxplorer", "vexxplorer", notices=write_notices)

LINUX_SYSTEM_PREFIXES = (
    "linux-vdso",
    "ld-linux",
    "libc.so",
    "libm.so",
    "libdl.so",
    "librt.so",
    "libpthread.so",
    "libresolv.so",
    "libstdc++.so",
    "libgcc_s.so",
    "libGL",
    "libEGL",
    "libvulkan",
    "libdrm",
    "libX11",
    "libXext",
    "libXcursor",
    "libXfixes",
    "libXi",
    "libXinerama",
    "libXrandr",
    "libXrender",
    "libXss",
    "libXtst",
    "libxcb",
    "libwayland",
    "libxkbcommon",
    "libasound",
    "libpulse",
    "libdbus",
    "libudev",
    "libfontconfig",
    "libfreetype",
    "libz.so",
    "libexpat",
    "libglib",
    "libgobject",
    "libgio",
    "libgmodule",
    "libnss",
    "libnsl",
    "libutil",
    "libmvec",
)


def arch_name() -> str:
    machine = platform.machine().lower()
    if machine in {"arm64", "aarch64"}:
        return "arm64"
    if machine in {"x86_64", "amd64"}:
        return "x64"
    return machine or "unknown"


def appimage_arch() -> str:
    machine = platform.machine().lower()
    if machine in {"arm64", "aarch64"}:
        return "aarch64"
    if machine in {"x86_64", "amd64"}:
        return "x86_64"
    return machine or "x86_64"


def bundle_macos_dylibs(app_dir: Path, exe: Path) -> None:
    frameworks = app_dir / "Contents" / "Frameworks"
    seen: dict[str, Path] = {}
    search_dirs: list[Path] = []
    queue: list[tuple[Path, Path]] = [(exe, exe.parent)]
    while queue:
        binary, orig_dir = queue.pop()
        if orig_dir not in search_dirs:
            search_dirs.append(orig_dir)
        out = subprocess.check_output(["otool", "-L", str(binary)], text=True)
        for line in out.splitlines()[1:]:
            dep = line.strip().split(" ", 1)[0]
            if not dep or dep.startswith(("/System/", "/usr/lib/", "@executable_path/", "@loader_path/")):
                continue
            dep_path: Path | None = None
            if dep.startswith("@rpath/"):
                name = dep.removeprefix("@rpath/")
                for candidate_dir in [*search_dirs, Path("/opt/homebrew/lib"), Path("/usr/local/lib")]:
                    candidate = candidate_dir / name
                    if candidate.exists():
                        dep_path = candidate
                        break
            else:
                candidate = Path(dep)
                if candidate.exists():
                    dep_path = candidate
            if dep_path is None:
                continue
            real = dep_path.resolve()
            frameworks.mkdir(parents=True, exist_ok=True)
            bundled = frameworks / dep_path.name
            if dep_path.name not in seen:
                seen[dep_path.name] = bundled
                shutil.copy2(real, bundled)
                os.chmod(bundled, 0o755)
                subprocess.check_call(
                    ["install_name_tool", "-id", f"@executable_path/../Frameworks/{dep_path.name}", str(bundled)]
                )
                queue.append((bundled, real.parent))
            subprocess.check_call(
                ["install_name_tool", "-change", dep, f"@executable_path/../Frameworks/{dep_path.name}", str(binary)]
            )
    if frameworks.is_dir():
        subprocess.run(
            ["install_name_tool", "-add_rpath", "@executable_path/../Frameworks", str(exe)],
            check=False,
            stderr=subprocess.DEVNULL,
        )


def package_macos(program: Program, build_dir: Path, out_dir: Path, version: str, make_dmg: bool) -> list[Path]:
    exes = program.binaries(build_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    stem = f"{program.file_name}-macOS-{arch_name()}"
    artifacts: list[Path] = []
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        app = stage / f"{program.name}.app"
        macos = app / "Contents" / "MacOS"
        resources = app / "Contents" / "Resources"
        macos.mkdir(parents=True)
        resources.mkdir(parents=True)
        for exe in exes:
            shutil.copy2(exe, macos)
            os.chmod(macos / exe.name, 0o755)
        shutil.copy2(ICONS / "vexxed.icns", resources / "vexxed.icns")
        shutil.copy2(ROOT / "LICENSE", resources / "LICENSE")
        plist = {
            "CFBundleDevelopmentRegion": "en",
            "CFBundleDisplayName": program.name,
            "CFBundleExecutable": program.binary,
            "CFBundleIconFile": "vexxed.icns",
            "CFBundleIdentifier": "app.vexxed." + program.binary.removeprefix("vexxed-"),
            "CFBundleInfoDictionaryVersion": "6.0",
            "CFBundleName": program.name,
            "CFBundlePackageType": "APPL",
            "CFBundleShortVersionString": version,
            "CFBundleVersion": version,
            "NSHighResolutionCapable": True,
            "LSMinimumSystemVersion": "14.0",
        }
        with (app / "Contents" / "Info.plist").open("wb") as handle:
            plistlib.dump(plist, handle)
        for exe in exes:
            bundle_macos_dylibs(app, macos / exe.name)
        if program.notices:
            program.notices(build_dir, resources, app / "Contents" / "Frameworks")
        if shutil.which("codesign"):
            subprocess.check_call(["codesign", "--force", "--deep", "--sign", "-", str(app)])
        zip_path = out_dir / f"{stem}.zip"
        if zip_path.exists():
            zip_path.unlink()
        subprocess.check_call(["ditto", "-c", "-k", "--sequesterRsrc", "--keepParent", str(app), str(zip_path)])
        artifacts.append(zip_path)
        if make_dmg and shutil.which("hdiutil"):
            dmg_stage = stage / "dmg"
            dmg_stage.mkdir()
            shutil.copytree(app, dmg_stage / app.name, symlinks=True)
            os.symlink("/Applications", dmg_stage / "Applications")
            dmg_path = out_dir / f"{stem}.dmg"
            if dmg_path.exists():
                dmg_path.unlink()
            create_dmg(
                [
                    "hdiutil",
                    "create",
                    "-volname",
                    program.name,
                    "-srcfolder",
                    str(dmg_stage),
                    "-ov",
                    "-format",
                    "UDZO",
                    str(dmg_path),
                ]
            )
            artifacts.append(dmg_path)
    return artifacts


def create_dmg(command: list[str]) -> None:
    for attempt in range(3):
        result = subprocess.run(command, text=True, stderr=subprocess.PIPE)
        if result.stderr:
            sys.stderr.write(result.stderr)
        if result.returncode == 0:
            return
        if "Resource busy" not in (result.stderr or "") or attempt == 2:
            raise subprocess.CalledProcessError(result.returncode, command, stderr=result.stderr)
        time.sleep(2)


def find_vc_redist_dlls() -> list[Path]:
    """The C++ runtime of Visual Studio, which not every computer has. Set by the Visual Studio command prompt."""
    redist = os.environ.get("VCToolsRedistDir")
    folders = sorted((Path(redist) / arch_name()).glob("Microsoft.VC*.CRT")) if redist else []
    if not folders:
        raise FileNotFoundError("Missing the C++ runtime: run this in the Visual Studio command prompt")
    return sorted(folders[-1].glob("*.dll"))


def package_windows(program: Program, build_dir: Path, out_dir: Path) -> list[Path]:
    exes = program.binaries(build_dir, ".exe")
    out_dir.mkdir(parents=True, exist_ok=True)
    zip_path = out_dir / f"{program.file_name}-Windows-{arch_name()}.zip"
    folder = program.file_name
    seen: set[str] = set()
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for exe in exes:
            archive.write(exe, f"{folder}/{exe.name}")
        for dll in sorted(build_dir.glob("*.dll")):
            seen.add(dll.name.lower())
            archive.write(dll, f"{folder}/{dll.name}")
        for dll in find_vc_redist_dlls():
            if dll.name.lower() not in seen:
                seen.add(dll.name.lower())
                archive.write(dll, f"{folder}/{dll.name}")
        archive.write(ROOT / "LICENSE", f"{folder}/LICENSE")
        if program.notices:
            with tempfile.TemporaryDirectory() as tmp:
                program.notices(build_dir, Path(tmp), None)
                for file in sorted(Path(tmp).rglob("*")):
                    if file.is_file():
                        archive.write(file, f"{folder}/{file.relative_to(tmp).as_posix()}")
    return [zip_path]


def bundle_linux_libs(exe: Path, lib_dir: Path) -> None:
    if not shutil.which("ldd"):
        return
    lib_dir.mkdir(parents=True, exist_ok=True)
    seen: set[str] = set()
    queue = [exe]
    while queue:
        binary = queue.pop()
        out = subprocess.check_output(["ldd", str(binary)], text=True)
        for line in out.splitlines():
            if "=>" not in line:
                continue
            soname, rest = [part.strip() for part in line.split("=>", 1)]
            if not soname or soname in seen or soname.startswith(LINUX_SYSTEM_PREFIXES):
                continue
            path_str = rest.split(" ", 1)[0]
            if not path_str or path_str == "not":
                continue
            src = Path(path_str)
            if not src.exists():
                continue
            seen.add(soname)
            dst = lib_dir / soname
            shutil.copy2(src.resolve(), dst)
            os.chmod(dst, 0o755)
            queue.append(dst)


def package_linux(program: Program, build_dir: Path, out_dir: Path, appimagetool: str | None) -> list[Path]:
    exes = program.binaries(build_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    artifacts: list[Path] = []
    tar_path = out_dir / f"{program.file_name}-Linux-{arch_name()}.tar.gz"
    folder = program.file_name
    desktop = f"{program.binary}.desktop"
    install_script = (
        "#!/usr/bin/env bash\n"
        "set -euo pipefail\n"
        "PREFIX=\"${1:-$HOME/.local}\"\n"
        "DIR=\"$(cd \"$(dirname \"$0\")\" && pwd)\"\n"
        + "".join(f"install -Dm755 \"$DIR/{exe.name}\" \"$PREFIX/bin/{exe.name}\"\n" for exe in exes) +
        f"install -Dm644 \"$DIR/{desktop}\" \"$PREFIX/share/applications/{desktop}\"\n"
        "install -Dm644 \"$DIR/icons/vexxed-256.png\" \"$PREFIX/share/icons/hicolor/256x256/apps/vexxed.png\"\n"
        "install -Dm644 \"$DIR/icons/vexxed-512.png\" \"$PREFIX/share/icons/hicolor/512x512/apps/vexxed.png\"\n"
        f"echo \"Installed {program.name} to $PREFIX\"\n"
    )
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        script_path = stage / "install.sh"
        script_path.write_text(install_script, encoding="utf-8")
        os.chmod(script_path, stat.S_IRWXU | stat.S_IRGRP | stat.S_IXGRP | stat.S_IROTH | stat.S_IXOTH)
        with tarfile.open(tar_path, "w:gz") as archive:
            for exe in exes:
                archive.add(exe, arcname=f"{folder}/{exe.name}")
            archive.add(ICONS / desktop, arcname=f"{folder}/{desktop}")
            archive.add(ICONS / "vexxed-256.png", arcname=f"{folder}/icons/vexxed-256.png")
            archive.add(ICONS / "vexxed-512.png", arcname=f"{folder}/icons/vexxed-512.png")
            archive.add(ROOT / "LICENSE", arcname=f"{folder}/LICENSE")
            archive.add(script_path, arcname=f"{folder}/install.sh")
            if program.notices:
                notices = stage / "notices"
                notices.mkdir()
                program.notices(build_dir, notices, None)
                for part in sorted(notices.iterdir()):
                    archive.add(part, arcname=f"{folder}/{part.name}")
        artifacts.append(tar_path)

        tool = appimagetool or shutil.which("appimagetool")
        if tool:
            appdir = stage / "AppDir"
            (appdir / "usr" / "bin").mkdir(parents=True)
            (appdir / "usr" / "share" / "applications").mkdir(parents=True)
            (appdir / "usr" / "share" / "icons" / "hicolor" / "256x256" / "apps").mkdir(parents=True)
            for exe in exes:
                bundled_exe = appdir / "usr" / "bin" / exe.name
                shutil.copy2(exe, bundled_exe)
                os.chmod(bundled_exe, 0o755)
                bundle_linux_libs(bundled_exe, appdir / "usr" / "lib")
            if program.notices:
                program.notices(build_dir, appdir / "usr" / "share", appdir / "usr" / "lib")
            shutil.copy2(ICONS / desktop, appdir / desktop)
            shutil.copy2(ICONS / desktop, appdir / "usr" / "share" / "applications" / desktop)
            shutil.copy2(ICONS / "vexxed-256.png", appdir / "vexxed.png")
            shutil.copy2(ICONS / "vexxed-256.png", appdir / ".DirIcon")
            shutil.copy2(ICONS / "vexxed-256.png", appdir / "usr" / "share" / "icons" / "hicolor" / "256x256" / "apps" / "vexxed.png")
            shutil.copy2(ROOT / "LICENSE", appdir / "LICENSE")
            apprun = appdir / "AppRun"
            apprun.write_text(
                "#!/bin/sh\n"
                "HERE=\"$(dirname \"$(readlink -f \"$0\")\")\"\n"
                "export LD_LIBRARY_PATH=\"$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\"\n"
                f"exec \"$HERE/usr/bin/{program.binary}\" \"$@\"\n",
                encoding="utf-8",
            )
            os.chmod(apprun, 0o755)
            out_appimage = out_dir / f"{program.file_name}-Linux-{appimage_arch()}.AppImage"
            if out_appimage.exists():
                out_appimage.unlink()
            env = os.environ.copy()
            env["ARCH"] = appimage_arch()
            env["APPIMAGE_EXTRACT_AND_RUN"] = "1"
            subprocess.check_call([tool, str(appdir), str(out_appimage)], env=env)
            os.chmod(out_appimage, 0o755)
            artifacts.append(out_appimage)
    return artifacts


def main(program: Program = EXPLORER) -> int:
    parser = argparse.ArgumentParser(description=f"Package {program.name} for the current OS.")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "release")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "build" / "packages")
    parser.add_argument("--version", default="0.1.0")
    parser.add_argument("--no-dmg", action="store_true", help="Skip macOS DMG creation")
    parser.add_argument("--appimagetool", default=None, help="Path to appimagetool binary on Linux")
    args = parser.parse_args()

    system = platform.system()
    if system == "Darwin":
        outputs = package_macos(program, args.build_dir, args.out_dir, args.version, not args.no_dmg)
    elif system == "Windows":
        outputs = package_windows(program, args.build_dir, args.out_dir)
    elif system == "Linux":
        outputs = package_linux(program, args.build_dir, args.out_dir, args.appimagetool)
    else:
        raise RuntimeError(f"Unsupported OS: {system}")
    for path in outputs:
        print(path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
