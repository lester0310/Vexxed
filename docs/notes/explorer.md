# Vexxed Explorer

**Vexxed Explorer** (`vexxed-explorer`) is an offline desktop viewer and Blender exporter for Vexx disc images and extracted game folders. It reads your disc in place without installing or modifying any game files.

## What you can open

- **GameCube** disc images (`.iso`, `.gcm`, `.rvz`, `.ciso`, `.wbfs`, `.gcz`)
- **PlayStation 2** disc images (`.iso`, `.bin`)
- **Xbox** disc images (`.iso`, `.xiso`, `.bin`)
- **Extracted game folders** for GameCube (`supertree0.tre`), Xbox (`supertree0–2.tre`), or PlayStation 2 (`STREE0.TRE`)

Once opened, the top bar and window title display a platform/region metadata badge (for example `GameCube EU`, `Xbox ROM`, `PS2 Proto`, or `PS2 EU`), file size, and archive counts. Click the badge or disc summary in the header to open the full **Disc metadata** popover.

Open a disc with **Open disc** (`Cmd+O` / `Ctrl+O`), **Open game folder** (`Cmd+Shift+O` / `Ctrl+Shift+O`), drag-and-drop onto the window, or pass a path on the command line:

```bash
./build/release/vexxed-explorer orig/rom.rvz
```

## Browsing and 3D preview

- **Search & filter:** filter by friendly name or disc path (`Cmd+F` / `Ctrl+F`), category (Vexx, Main characters, Enemies, Bosses, Movie characters, Objects, Worlds 1–6, Other levels, Other models), and type (Characters, Fixed models, Levels).
- **3D viewport:** displays fixed models (`.mtf`), characters (`.atf`), and full levels (`.atr`) with textures, wireframe, and skeleton bone overlays, plus a background color picker.
- **Camera controls:**
  - Drag with left mouse button (or `W A S D`) to orbit
  - `Shift` + drag (or right/middle drag, or `Shift + W A S D`) to pan
  - Scroll wheel (or `+` / `-`) to zoom
  - Double-click viewport or press `R` to reset camera
- **Animations & facial expressions:** click any compatible animation in the Details panel to play skeletal animation and facial morph expressions live in the viewport. The camera frames the entire animation range automatically. Use `Space` to play/pause, `,` / `.` (or `[` / `]`) to step frame by frame, loop toggle, speed cycle (`0.25x`–`2x`), and timeline scrubber.

## Exporting for Blender (`.glb`)

- **Single export:** select any model, character, or level and click **Export GLB...** (`Cmd+E` / `Ctrl+E`). For characters, check or uncheck individual animations in the Details panel (or use **Select all** / **Select none**).
- **Batch export:** check the boxes next to multiple items in the Results list (or `Cmd`/`Ctrl`+click, `Shift`+click for a range, or **Select all**), then click **Export N...** to export all selected items into one folder. If some of the files exist already, it asks whether to replace or keep them. Characters include their preferred animations (or your checked animations for the active character).
- **Safe writes & cancellation:** exports run in the background with a progress bar and **Cancel** button in the footer. Output files are written atomically so cancelled or failed exports never overwrite an existing file.
- **Note on levels:** level exports omit the sky and game lighting, and characters stand in their initial pose.

## Settings persistence

Vexxed Explorer remembers your window size, recent discs/folders (up to 6), last open folder, and last export folder in `explorer.txt` inside your user application data directory:

- **macOS:** `~/Library/Application Support/Vexxed/Vexxed Explorer/explorer.txt`
- **Windows:** `%APPDATA%\Vexxed\Vexxed Explorer\explorer.txt`
- **Linux:** `${XDG_DATA_HOME:-~/.local/share}/Vexxed/Vexxed Explorer/explorer.txt`

## Building and packaging

```bash
cmake --preset release
cmake --build --preset release --target vexxed-explorer
python3 tools/package_explorer.py --build-dir build/release --out-dir build/packages
```

`tools/package_explorer.py` builds:

- **macOS:** `Vexxed Explorer.app` bundle (with bundled non-system dylibs and ad-hoc signature) packed into `.zip` and `.dmg`
- **Windows:** `Vexxed-Explorer-Windows-x64.zip` with `vexxed-explorer.exe`, and all DLLs it needs, also those of Visual C++. Unpack the whole folder, then start the `.exe`. Run the script in the Visual Studio command prompt
- **Linux:** `Vexxed-Explorer-Linux-x86_64.AppImage` (when `appimagetool` is installed) and `Vexxed-Explorer-Linux-x64.tar.gz` with desktop entry, icons, and `install.sh`

The `.github/workflows/package-explorer.yml` workflow automates packaging across all three platforms and starts each packed program once:

- A push to `tool/explorer`, or a manual start, only makes downloads on the page of the run.
- A tag `explorer-v*` also publishes them as a release.
