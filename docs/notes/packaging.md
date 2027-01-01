# Packaging

```bash
python3 tools/package_game.py
```

Build first. On macOS this puts `Vexxed.app`, with the libraries that it loads inside, into a `.dmg` in `build/packages`; on Windows it
makes a `.zip`, and on Linux an `.AppImage` (give the path of `appimagetool` with `--appimagetool`). On GitHub, the workflow
[**Package Vexxed**](https://github.com/lester0310/Vexxed/actions/workflows/package-game.yml) builds all three on request.
It attaches packages to the run and starts each app for 20 seconds without a disc. Check the setup screenshots and
[go through the release checklist](next-steps.md) before publishing a release.

The macOS app runs on the version of macOS that built it or newer. It is not notarized, so a Mac asks before it opens it.
All three package builds require FFmpeg for PlayStation 2 and Xbox movies. Dawn and nod come to the build
without license files, so theirs are kept in `assets/licenses`.

It packages [Vexxed Level Editor](editor.md) and [Vexxplorer](vexxplorer.md), too, and starts each of them for 15 seconds.

## Making a release

The workflow [**Release**](https://github.com/lester0310/Vexxed/actions/workflows/release.yml) builds every download from one commit and puts
them into a draft. Nobody but the owners of the repository sees a draft.

1. Push `main` and wait until **Build** has passed.
2. Open **Release**, press **Run workflow**, and give the version without a `v`, such as `0.1.0-beta`. A version with a `-` becomes a pre-release.
3. Open the draft on the [releases page](https://github.com/lester0310/Vexxed/releases) and [test its files](next-steps.md#test-the-packages).
4. Press **Publish release**. GitHub makes the tag `v0.1.0-beta` only then.

If a test fails, delete the draft, repair the fault and start again. The draft holds 11 files: the game, the editor and Vexxplorer for
Windows, Linux and macOS, the Android app, and the source of the FFmpeg in that app, [as its license asks](ffmpeg.md#releasing-a-build-that-has-it).
The workflow stops if the Android key is missing. The text comes from the part of the [changelog](../../CHANGELOG.md) with the same version, or from "Not released yet" if
there is none (`tools/release_notes.py`).

## Android

```bash
tools/build_ffmpeg.sh android  # for the movies of the PlayStation 2 and Xbox; needs ANDROID_HOME
cd android
./gradlew :app:assembleRelease
```

This needs JDK 21, the Android SDK and NDK, and Rust ([versions, installation and what is different](android.md)). The app
is for Android 10 or later on 64-bit ARM, and has no game files inside: it asks for your disc image at the first start. The workflow
[**Android**](https://github.com/lester0310/Vexxed/actions/workflows/android.yml) builds it for each change and attaches it to the run.

> [!WARNING]
> Uninstalling the app deletes its saved games, mods and the installed game. An update must have the same [signing key](android.md#the-key) as the
> app that is there.

## Linux desktop integration

The AppImage runs in place. A normal launch leaves your desktop settings alone. To add Vexxed to your
application menu and dock, keep the AppImage where you want it and run the following command from that
folder. Substitute the filename of your verified build.

```bash
./Vexxed-0.1.0-beta-Linux-x86_64.AppImage --install-desktop
```

Launch **Vexxed** from the application menu. If you move or rename the AppImage, repeat the command at
its new location. To remove the launcher and icon, run

```bash
./Vexxed-0.1.0-beta-Linux-x86_64.AppImage --uninstall-desktop
```

Both commands use Python 3 and apply only to your account. They leave the AppImage, game data, settings,
mods and saves in place. On GNOME, the installer also uses `gio` to set the file icon when the desktop
supports custom icons. On Ubuntu 26.10, we verified the Vexxed icon in both the file manager and the dock.
Other file managers may show a generic icon. Playing requires neither Python nor
desktop integration.
