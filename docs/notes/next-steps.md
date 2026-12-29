# Preparing the test release

The current milestone is **Polish and release**. The [function list](../FUNCTIONS.md) has no open entries.
The [dashboard](../dashboard.html) also tracks work that requires a packaged build, a controller or a playthrough.

## Linux download warning

Chrome flagged a ZIP containing the AppImage during a Linux download. The cause is unresolved. Hold that download from distribution while investigating.

- Identify the workflow run and record the exact Chrome message. If the original ZIP is available, compare its SHA-256 with the [GitHub Actions artifact digest](https://docs.github.com/en/actions/tutorials/store-and-share-data#validating-artifacts). The digest covers the ZIP, including its packaging. A match establishes which artifact was downloaded.
- Review the package and its build inputs before release. The Linux job currently downloads `appimagetool` from a moving `continuous` URL without verifying a pinned checksum. This is a reproducibility concern. There is no evidence yet linking it to the warning.

## Linux desktop icons

The Ubuntu 26.10 test on 2026-12-29 reached the game after disc selection on the default desktop. The file manager showed no Vexxed icon for the AppImage, and the running game had no Vexxed icon in the dock.

Retest with a verified build that includes [optional desktop integration](../../README.md#linux-desktop-integration).

1. Launch the AppImage normally. It should open without creating a desktop entry. File managers without an [AppImage thumbnailer](https://docs.appimage.org/reference/appdir.html) may show a generic file icon.
2. Run `--install-desktop` as the desktop user. Check the AppImage icon in GNOME Files and the new Vexxed entry in the application menu.
3. Launch from the menu. Check the dock during disc selection and after the game starts. Both windows use the same [SDL application ID](https://wiki.libsdl.org/SDL3/README-wayland), `vexxed`.
4. Run `--uninstall-desktop`. Check that the menu entry disappears and that the AppImage still starts with your existing saves and settings.

## Test the packages

1. Run [Package Vexxed](https://github.com/lester0310/Vexxed/actions/workflows/package-game.yml) for the commit being tested. Check the Windows ZIP, Linux AppImage and macOS DMG. The workflow attaches them to the run. Publishing downloads is a separate step.
2. Check the **Start it** step and the corresponding `started-*` screenshot for each system. The step checks that the process stays alive for 20 seconds without a disc. Confirm that the screenshot actually shows a usable setup window.
3. On each system, launch the packaged app with a fresh profile. Select a [supported disc image](discs.md), finish setup, quit and relaunch without the image. Check the title screen, menus and the first playable level.
4. Change a key binding and a graphics option. Save after a heart, quit, then load the slot and check that progress and settings survived. Test controller vibration, unplugging and reconnecting on hardware.
5. Check speech, music and movie playback. The Windows workflow skips FFmpeg, so expect PlayStation 2 and Xbox movies only in the macOS and Linux packages. Check the [FFmpeg notices](ffmpeg.md) and bundled licenses before distributing builds.

For each report, include the commit, package version, OS, graphics backend, disc region, steps to reproduce and what happened. Keep disc images and extracted game files out of reports.

## Checks for the test build

Run these from the repository root after a [release build](../../README.md#building). The last three commands use your own European GameCube disc. The installer test uses a temporary destination.

```bash
ctest --test-dir build/release --output-on-failure
python3 -m unittest discover -s tests
python3 tools/list_functions.py --check
python3 tools/generate_dashboard.py --check
./build/release/installer_test orig/rom.rvz
python3 tools/check_levels.py orig/rom.rvz
python3 tools/check_scenes.py --mode repeat --disc orig/rom.rvz
```

The level check runs 60 frames in each level with a player start. The scene check compares two captures of each of five scenes on the same machine. A match shows repeatability. Visual accuracy still needs a comparison with the original.

## Gameplay checks still open

- Repeat the first level from the title screen, then finish a game through the credits. The 60-heart portal was tested separately.
- Win both Sumo fights, the Mummy fight, all three forms of Yabu and both hard minigames without test assistance.
- Record full routes for [all 81 hearts](hearts.md). Include the moving poles, the crate in Podling Garden and the plates in Daggercrag.
- Compare movement, lighting, timing and sound with the original in Dolphin. The collision hit test is the only direct comparison with the original code so far.

## How a file is ported

1. Read the whole file in Vexx Decompiled, in its newest version, and its rows in [progress/functions](../progress/functions).
2. Write what is `partly` or `missing`, as clean and fast code of the port. The original's code is read, not copied.
3. Look at the values in the game's files too: what no object uses can be marked `unneeded`, with the reason.
4. Test it: with a test of its own, against the original's code where that can run, and in a level that uses it.
5. Change the marks and notes, then run `python3 tools/list_functions.py` and `python3 tools/generate_dashboard.py`.

A file is finished when none of its functions is `partly`, `missing` or `unchecked`. An area is finished when all its files are.

## Earlier review of level files

The review on 27 December 2026 covered 68 levels and four small games. It recorded these findings.

- **Links.** Every cause, condition, event and channel that they use is handled, or has no effect in the original either: "Mat", "Shadow", the lights
  of the kind "Static Light Ambient" (their function is empty on the GameCube), "jlvl" (the port always loads levels new). One thing is left out: the
  jewel `Sigil_7` in the igloo does not hop when the level begins.
- **Settings of objects.** The port reads all that the original uses, but for the distances at which things fade out (`a_ndd`, `a_mdd`, `p_nd`, `p_md`),
  which are left out on purpose. Some settings are not read by the original: `tad`, the speeds of the chandelier, `hva`, `vid`.
