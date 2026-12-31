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
