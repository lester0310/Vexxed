# Vexxplorer

**Vexxplorer** (`vexxplorer`) is an offline desktop viewer for Vexx disc images and extracted game folders. It exports models for Blender and imports your own for the game. It reads your disc in place without installing or modifying any game files.

## What you can open

- **GameCube** disc images (`.iso`, `.gcm`, `.rvz`, `.ciso`, `.wbfs`, `.gcz`)
- **PlayStation 2** disc images (`.iso`, `.bin`)
- **Xbox** disc images (`.iso`, `.xiso`, `.bin`)
- **Extracted game folders** for GameCube (`supertree0.tre`), Xbox (`supertree0–2.tre`), or PlayStation 2 (`STREE0.TRE`)

Once opened, the top bar and window title display a platform/region metadata badge (for example `GameCube EU`, `Xbox ROM`, `PS2 Proto`, or `PS2 EU`), file size, and archive counts. Click the badge or disc summary in the header to open the full **Disc metadata** popover.

Open a disc with **Open disc** (`Cmd+O` / `Ctrl+O`), **Open game folder** (`Cmd+Shift+O` / `Ctrl+Shift+O`), drag-and-drop onto the window, or pass a path on the command line:

```bash
./build/release/vexxplorer orig/rom.rvz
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

## Importing your own models (`.glb`)

- Select a character or a fixed model, then click **Import GLB...** or drop a `.glb` file on the window. The file is checked first. If the game cannot use it, the footer says why, and nothing changes.
- A copy goes into `mods/my-models/` in the folder of the game (not of Vexxplorer), and the game shows it when its next level begins.
- The preview then shows your model. **Show original** switches to that of the disc, **Remove** deletes the copy, and **Copy path** tells where it is.
- Yellow lines tell what the game does differently from Blender, such as a bone that it does not know, or that another mod is shown instead.

What to keep in mind in Blender is in [the notes about mods](mods.md#your-own-models-glb).

## Settings persistence

Vexxplorer remembers your window size, recent discs/folders (up to 6), last open folder, last export folder, and last import folder in `explorer.txt` inside your user application data directory:

- **macOS:** `~/Library/Application Support/Vexxed/Vexxplorer/explorer.txt`
- **Windows:** `%APPDATA%\Vexxed\Vexxplorer\explorer.txt`
- **Linux:** `${XDG_DATA_HOME:-~/.local/share}/Vexxed/Vexxplorer/explorer.txt`

## Building and packaging

```bash
cmake --preset release
cmake --build --preset release --target vexxplorer
python3 tools/package_explorer.py --build-dir build/release --out-dir build/packages
```

`tools/package_explorer.py` builds:

- **macOS:** `Vexxplorer.app` bundle (with bundled non-system dylibs and ad-hoc signature) packed into `.zip` and `.dmg`
- **Windows:** `Vexxplorer-Windows-x64.zip` with `vexxplorer.exe`, and all DLLs it needs, also those of Visual C++. Unpack the whole folder, then start the `.exe`. Run the script in the Visual Studio command prompt
- **Linux:** `Vexxplorer-Linux-x86_64.AppImage` (when `appimagetool` is installed) and `Vexxplorer-Linux-x64.tar.gz` with desktop entry, icons, and `install.sh`

The `.github/workflows/package-explorer.yml` workflow automates packaging across all three platforms and starts each packed program once:

- A push to `tool/explorer`, or a manual start, only makes downloads on the page of the run.
- A tag `explorer-v*` also publishes them as a release of their own, at once. The [releases of Vexxed](packaging.md#making-a-release) have Vexxplorer, too.
