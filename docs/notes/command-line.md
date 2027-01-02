# Command line and tools

For developers and the curious. To play, none of this is needed. The commands start in the folder of the repository, after [a build](../../DEVELOPMENT.md#building).

`./build/release/vexxed` starts the installed game, or setup if there is none. A disc image or a game folder can be given directly, which leaves out
setup for that run: `./build/release/vexxed orig/rom.rvz` ([which discs work](discs.md)).

## Options

| Option | What it does |
|---|---|
| `--texture NAME` | Shows another texture of the game |
| `--text NAME` | Shows the texts of a file in the game's font, such as `data/text/german/mainmenu.txm` |
| `--model NAME` | Shows a 3D model, turning slowly, such as `data/actors/jinx/jinx_model.atf` (Vexx) |
| `--level NAME` | Shows a level, turning slowly, such as `data/levels/world2/final/daggercrag/daggercrag.atr` |
| `--hour H` | Shows the level of `--level` at this time of day, from 0 to 24 ([notes](sky.md)) |
| `--play` | Lets you move Vexx through the level of `--level`, with its music |
| `--menu NAME` | Opens this menu instead of the beginning of the game; `-` opens none ([notes](menus.md)) |
| `--saves FOLDER` | Keeps the saved games in this folder |
| `--sound NAME` | Plays this sound of the game, by name or number, instead of the music ([notes](sound.md)) |
| `--movie NAME` | Plays a movie of the game, such as `Cine1`. Enter, Space or Start skips it ([notes](movies.md)) |
| `--language NAME` | Of the menus, and of the speech in the movie: English, French, German, Italian or Spanish |
| `--mod FOLDER` | Uses the files in this folder instead of those on the disc. Can be given more than once ([notes](mods.md)) |
| `--no-mods` | Leaves out all mods |
| `--god`, `--fly` | Starts with this cheat: enemies, fire and lava do not hurt Vexx, or he may fly |
| `--silent` | Plays no sound |
| `--new-version X` | The main menu says that version X is there, without asking GitHub, for pictures ([notes](updates.md)) |
| `--headless` | Opens no window and plays no sound, for tests while you use the computer. Use it with `--screenshot` or `--frames` |
| `--no-bars` | Hides the dark bars of scenes, for a video |
| `--inside` | Looks around the level from where Vexx stands |
| `--times` | Shows what each part of a frame costs, like the key F ([notes](frame-times.md)) |
| `--benchmark` | Lets Vexx run a fixed way through the level of `--level`, and prints these times |
| `--collision` | Shows what is solid in the level: green is flat, orange is steep, blue is seen from below, pink is slippery |
| `--turn DEGREES` | Turns the model or level by this angle at the start. At 0, characters look at you |
| `--turn-speed N` | Turns it by this many degrees per second, normally 30 |
| `--animation NAME` | Moves the character of `--model`, such as `data/actors/jinx/animations/jinx_walk.anm` |
| `--expression NAME` | Shows this facial expression on the character of `--model` ([notes](facial-expressions.md)) |
| `--effect NAME` | Shows a particle effect again and again, such as `glows/latern_glow.eff` ([notes](particles.md)) |
| `--window W,H` | Size of the window, instead of the one from the options. A wide one, such as `1280,720`, shows more at the sides |
| `--height N` | Draws with this many lines, such as 2160 for 4K, whatever the size of the window |
| `--from X,Y,Z,DEGREES` | Vexx starts with his feet here in the level. The key left of 1 (or F3) shows these numbers on screen while you play |
| `--entrance NAME` | Vexx starts at the object with this name, as if he came from another level |
| `--value FILE,N,VALUE` | Sets a value of the saved game at the start: `game,69,1` allows the stone power in Dragonsreach ([notes](powers.md)) |
| `--day SECONDS` | A whole day passes in this time |
| `--input FILE` | Plays the input in this file ([notes](recording.md)) |
| `--path FILE` | Flies the camera along the points in this file ([notes](recording.md)) |
| `--record FILE` | Writes every picture to a file or pipe, and the sound to `FILE.wav` ([notes](recording.md)) |
| `--time SECONDS` | Starts the movements at this moment |
| `--line N` | Starts with text number N |
| `--screenshot FILE.bmp` | Saves the picture, then closes |
| `--frames N` | Closes after N frames |

## Playing one level

```bash
./build/release/vexxed orig/rom.rvz --level data/levels/world1/split/ac1/ac1.atr --play
```

The [controls](../../README.md#controls) are those of the game. These help with development:

| | Keyboard | Controller |
|---|---|---|
| Fly with the camera, or play again (not in a game started from the menus) | `P` | `Start` |
| Show the solid surfaces, or the level | `V` | |
| Show what each part of a frame costs | `F` | |

## Flying through a level

With `--level` alone, the camera turns slowly by itself until you move it:

| | Keyboard and mouse | Controller |
|---|---|---|
| Move | `W` `A` `S` `D` | Left stick |
| Up and down | `E` and `Q` | `R` and `L` |
| Look around | Click, then move the mouse; or the arrow keys | Right stick |
| Faster | `Shift`; the mouse wheel changes the normal speed | `A` |
| Back to the start | `R` | `Y` |
| Walls stop the camera, or not | `C` | `B` |
| Show the solid surfaces, or the level | `V` | `X` |

The keys count by their place on an American keyboard. The controller's buttons have the names of the GameCube's.

## Looking at the game's files

From a European GameCube disc (`GJXP51`), Vexxed installs **six files**; [other discs](game-folder.md#other-discs) have their own. The paths and capitalization
below are relative to the installed `game` folder.

| File | Bytes | Contents |
|---|---:|---|
| `supertree0.tre` | 740,577,544 | Game data, including levels, menus, textures and sound |
| `Data/Videos/Open-p.thp` | 24,913,760 | Opening movie |
| `Data/Videos/Attr-g-p.thp` | 42,745,536 | Attract movie |
| `Data/Videos/Cine1-ep.thp` | 147,872,128 | Cinematic 1 |
| `Data/Videos/Cine2-ep.thp` | 95,433,728 | Cinematic 2 |
| `Data/Videos/Cine3-ep.thp` | 110,793,792 | Cinematic 3 |
| **Total** | **1,162,336,488** | |

| System | Installed game folder |
|---|---|
| Windows | `%APPDATA%\Vexxed\Vexxed\game` |
| Linux | `${XDG_DATA_HOME:-$HOME/.local/share}/Vexxed/Vexxed/game` |
| macOS | `~/Library/Application Support/Vexxed/Vexxed/game` |
| Android | `/sdcard/Android/data/app.vexxed/files/game` |

Setup compares the **unpacked disc** with SHA-1 `35f69444fd214b865752a7f8fa7dd351f24fc773`.
A mismatch shows a warning and setup continues for `GJXP51`. Vexxed reads the archive in place and
zeros one unused private entry while copying it. The installed archive therefore has a different checksum.
Setup checks the remaining entries and all five movies before renaming `game.partial` to `game`.
Your image stays untouched and you can play without it. See the [verification details](game-folder.md).

To inspect the installation, pass the **folder containing `supertree0.tre`** to `vexxed-files`.
For example, set `game` to the folder for your system and run the commands below.

```bash
# macOS
game="$HOME/Library/Application Support/Vexxed/Vexxed/game"
# Linux
# game="${XDG_DATA_HOME:-$HOME/.local/share}/Vexxed/Vexxed/game"

./build/release/vexxed-files "$game" check
./build/release/vexxed-files "$game" movies
./build/release/vexxed-files "$game" list textures/frontend
./build/release/vexxed-files "$game" models world2
./build/release/vexxed-files "$game" animations jinx
./build/release/vexxed-files "$game" levels
./build/release/vexxed-files "$game" effects ac1
./build/release/vexxed-files "$game" links
./build/release/vexxed-files "$game" sounds music
./build/release/vexxed-files "$game" sound MenuMusic menu.wav
./build/release/vexxed-files "$game" extract orig/files data/text
./build/release/vexxed-files "$game" gltf 'data\actors\jinx\jinx_model.atf' orig/vexx.glb jinx_run.anm jinx_idle-normal.anm
./build/release/vexxed-files "$game" gltf 'data\levels\world6\final\level1\igloo_inside\igloo_inside.atr' orig/igloo.glb
./build/release/vexxed-files "$game" import 'data\actors\jinx\jinx_model.atf' orig/vexx.glb orig/my-mod
```

On Windows, use PowerShell.

```powershell
$game = Join-Path $env:APPDATA 'Vexxed\Vexxed\game'
.\build\release\vexxed-files.exe "$game" check
.\build\release\vexxed-files.exe "$game" movies
```

You can also substitute the path to your disc image, [of any console](discs.md), for the folder. The `extract` command exports loose
files for inspection. The `gltf` command saves a character with its bones and
the named animations for Blender, or a level with its objects (without the sky). Blender shows a level without the game's
light, because glTF has no place for it; the game's texture layers are in the custom properties of each material. The `import` command
puts a model from Blender into the folder of a mod ([notes](mods.md)). To install the game, launch `vexxed` without a path.

For a graphical browser with 3D model, level, animation and facial expression previews plus single and batch `.glb` export, and import of your own models, run `vexxplorer` (see [docs/notes/vexxplorer.md](vexxplorer.md)).

The extracted files belong to the game's owners. Do not share them or add them to this repository.
