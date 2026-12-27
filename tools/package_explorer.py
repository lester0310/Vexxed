#!/usr/bin/env python3
"""Packages Vexxed Explorer for macOS, Windows, or Linux from a built binary."""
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
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICONS = ROOT / "assets" / "icons"


def arch_name() -> str:
    machine = platform.machine().lower()
    if machine in {"arm64", "aarch64"}:
        return "arm64"
    if machine in {"x86_64", "amd64"}:
        return "x64"
    return machine or "unknown"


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
        subprocess.run(["install_name_tool", "-add_rpath", "@executable_path/../Frameworks", str(exe)],
                       check=False, stderr=subprocess.DEVNULL)


def package_macos(build_dir: Path, out_dir: Path, version: str, make_dmg: bool) -> list[Path]:
    exe = build_dir / "vexxed-explorer"
    if not exe.is_file():
        raise FileNotFoundError(f"Missing binary: {exe}")
    out_dir.mkdir(parents=True, exist_ok=True)
    stem = f"Vexxed-Explorer-macOS-{arch_name()}"
    artifacts: list[Path] = []
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        app = stage / "Vexxed Explorer.app"
        macos = app / "Contents" / "MacOS"
        resources = app / "Contents" / "Resources"
        macos.mkdir(parents=True)
        resources.mkdir(parents=True)
        bundled_exe = macos / "vexxed-explorer"
        shutil.copy2(exe, bundled_exe)
        os.chmod(bundled_exe, 0o755)
        shutil.copy2(ICONS / "vexxed.icns", resources / "vexxed.icns")
        shutil.copy2(ROOT / "LICENSE", resources / "LICENSE")
        plist = {
            "CFBundleDevelopmentRegion": "en",
            "CFBundleDisplayName": "Vexxed Explorer",
            "CFBundleExecutable": "vexxed-explorer",
            "CFBundleIconFile": "vexxed.icns",
            "CFBundleIdentifier": "org.vexxed.explorer",
            "CFBundleInfoDictionaryVersion": "6.0",
            "CFBundleName": "Vexxed Explorer",
            "CFBundlePackageType": "APPL",
            "CFBundleShortVersionString": version,
            "CFBundleVersion": version,
            "NSHighResolutionCapable": True,
            "LSMinimumSystemVersion": "14.0",
        }
        with (app / "Contents" / "Info.plist").open("wb") as handle:
            plistlib.dump(plist, handle)
        bundle_macos_dylibs(app, bundled_exe)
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
            subprocess.check_call(
                ["hdiutil", "create", "-volname", "Vexxed Explorer", "-srcfolder", str(dmg_stage),
                 "-ov", "-format", "UDZO", str(dmg_path)]
            )
            artifacts.append(dmg_path)
    return artifacts


def package_windows(build_dir: Path, out_dir: Path) -> list[Path]:
    exe = build_dir / "vexxed-explorer.exe"
    if not exe.is_file():
        raise FileNotFoundError(f"Missing binary: {exe}")
    out_dir.mkdir(parents=True, exist_ok=True)
    zip_path = out_dir / f"Vexxed-Explorer-Windows-{arch_name()}.zip"
    folder = "Vexxed-Explorer"
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        archive.write(exe, f"{folder}/vexxed-explorer.exe")
        for dll in sorted(build_dir.glob("*.dll")):
            archive.write(dll, f"{folder}/{dll.name}")
        archive.write(ROOT / "LICENSE", f"{folder}/LICENSE")
    return [zip_path]


def package_linux(build_dir: Path, out_dir: Path) -> list[Path]:
    exe = build_dir / "vexxed-explorer"
    if not exe.is_file():
        raise FileNotFoundError(f"Missing binary: {exe}")
    out_dir.mkdir(parents=True, exist_ok=True)
    tar_path = out_dir / f"Vexxed-Explorer-Linux-{arch_name()}.tar.gz"
    folder = "Vexxed-Explorer"
    install_script = (
        "#!/usr/bin/env bash\n"
        "set -euo pipefail\n"
        "PREFIX=\"${1:-$HOME/.local}\"\n"
        "DIR=\"$(cd \"$(dirname \"$0\")\" && pwd)\"\n"
        "install -Dm755 \"$DIR/vexxed-explorer\" \"$PREFIX/bin/vexxed-explorer\"\n"
        "install -Dm644 \"$DIR/vexxed-explorer.desktop\" \"$PREFIX/share/applications/vexxed-explorer.desktop\"\n"
        "install -Dm644 \"$DIR/icons/vexxed-256.png\" \"$PREFIX/share/icons/hicolor/256x256/apps/vexxed.png\"\n"
        "install -Dm644 \"$DIR/icons/vexxed-512.png\" \"$PREFIX/share/icons/hicolor/512x512/apps/vexxed.png\"\n"
        "echo \"Installed Vexxed Explorer to $PREFIX\"\n"
    )
    with tempfile.TemporaryDirectory() as tmp:
        script_path = Path(tmp) / "install.sh"
        script_path.write_text(install_script, encoding="utf-8")
        os.chmod(script_path, stat.S_IRWXU | stat.S_IRGRP | stat.S_IXGRP | stat.S_IROTH | stat.S_IXOTH)
        with tarfile.open(tar_path, "w:gz") as archive:
            archive.add(exe, arcname=f"{folder}/vexxed-explorer")
            archive.add(ICONS / "vexxed-explorer.desktop", arcname=f"{folder}/vexxed-explorer.desktop")
            archive.add(ICONS / "vexxed-256.png", arcname=f"{folder}/icons/vexxed-256.png")
            archive.add(ICONS / "vexxed-512.png", arcname=f"{folder}/icons/vexxed-512.png")
            archive.add(ROOT / "LICENSE", arcname=f"{folder}/LICENSE")
            archive.add(script_path, arcname=f"{folder}/install.sh")
    return [tar_path]


def main() -> int:
    parser = argparse.ArgumentParser(description="Package Vexxed Explorer for the current OS.")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "release")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "build" / "packages")
    parser.add_argument("--version", default="0.1.0")
    parser.add_argument("--no-dmg", action="store_true", help="Skip macOS DMG creation")
    args = parser.parse_args()

    system = platform.system()
    if system == "Darwin":
        outputs = package_macos(args.build_dir, args.out_dir, args.version, not args.no_dmg)
    elif system == "Windows":
        outputs = package_windows(args.build_dir, args.out_dir)
    elif system == "Linux":
        outputs = package_linux(args.build_dir, args.out_dir)
    else:
        raise RuntimeError(f"Unsupported OS: {system}")
    for path in outputs:
        print(path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
