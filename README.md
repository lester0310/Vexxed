<p align="center">
  <img src="docs/images/hero.jpg" alt="Vexx reaches forward with the Astani War Talons in front of two large glowing eyes." width="100%">
</p>

# Vexxed

*A native port of **Vexx** for Windows, Linux and macOS, with an Android version in development*

![Status](https://img.shields.io/badge/Status-Preparing%20a%20test%20release-orange?style=flat-square)
![Progress](https://img.shields.io/badge/Tasks%20done-60%20%2F%2072-d29922?style=flat-square)
![Playable](https://img.shields.io/badge/Playable-Much%20of%20the%20game-d29922?style=flat-square)
![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20Linux%20%7C%20macOS%20%7C%20Android%20(in%20development)-6a5acd?style=flat-square)
![Language](https://img.shields.io/badge/Language-C%2B%2B20-00599c?style=flat-square&logo=cplusplus&logoColor=white)
![Build](https://img.shields.io/badge/Build-CMake-064f8c?style=flat-square&logo=cmake&logoColor=white)

[![Source](https://img.shields.io/badge/Source-Vexx%20Decompiled-2f80ed?style=flat-square&logo=github&logoColor=white)](https://github.com/lester0310/Vexx-Decompiled)
[![Powered by Aurora](https://img.shields.io/badge/Powered%20by-Aurora-8a2be2?style=flat-square)](https://github.com/encounter/aurora)
[![License](https://img.shields.io/badge/License-MIT-lightgrey?style=flat-square)](LICENSE)

### **[HOW IT WORKS](#how-it-works) | [REQUIREMENTS](#requirements) | [BUILDING](#building) | [MODS](#mods) | [LAYOUT](#project-layout) | [PROGRESS](#progress) | [CREDITS](#credits)**

<a href="#progress"><picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/progress/phase-dark.svg">
  <img src="docs/images/progress/phase-light.svg" alt="Current milestone of the port, how many functions of the original game are written, and how many tasks are done" width="100%">
</picture></a>

<p align="center">
  <a href="https://youtu.be/BOLLAWdfNJ8"><img src="docs/images/trailer.jpg" alt="Watch the trailer of Vexxed on YouTube: Vexx stands ready to fight, next to the logo of the game." width="70%"></a>
  <br>
  <b><a href="https://youtu.be/BOLLAWdfNJ8">Watch the trailer on YouTube</a></b> (55 seconds, 4K, with quick cuts and flashing lights)
</p>

> [!IMPORTANT]
> **We’re preparing a test release.** The first level has been completed with scripted input. A full playthrough is still unverified.

**What works**
- In our tests, Vexxed played just as well on Linux (Ubuntu 26.10 AppImage) as on macOS (Apple Silicon)
- All 74 levels with a player start ran for 60 frames each on macOS with the European GameCube disc
- Vexx's moves, attacks and powers, the enemies and bosses, puzzles, cameras and small games
- Menus, four save slots with played time, movies, music, sounds and speech in five languages
- PC extras: wide screens up to 32:9, up to 4K, high frame rates, remappable keys, [mods](docs/notes/mods.md) and cheats ([all extras](docs/notes/pc-port-features.md))
- Setup for GameCube, PlayStation 2 and Xbox disc images ([tested versions and differences](docs/notes/discs.md))

**What is still missing**
- A complete run to the credits, including unassisted boss wins. The 60-heart portal has been tested separately.
- A side-by-side comparison with the original game
- Public downloads and broader gameplay testing, especially on Windows and Android
- A way to import GameCube saves in the game

**In development**
- **Android version.** Setup from a disc image, menus, movies and the start of the first level have been tried on one Android phone, with
  touch controls. It needs Android 10 or later on `arm64-v8a`, and for now you [build it yourself](#android).
- **Vexxed Level Editor** (coming soon). It changes the levels of your own copy of the game and makes new worlds from `.glb` maps.
  The results are [mods](#mods). It is on a branch of its own and not in this version yet.

[What is ported, and what is not](docs/PORTING-PROGRESS.md) lists every part, and [the plan](docs/notes/next-steps.md) says what comes next.

> [!NOTE]
> This repository contains **no game assets**: no levels, models, textures, music or movies. To play, you
> will need your own, legally obtained copy of **Vexx**. Setup accepts GameCube, PlayStation 2 and Xbox images.
> The European GameCube release (`GJXP51`) is the best tested. Other GameCube regions and the retail Xbox release remain untested.
> Support for the November 2002 PlayStation 2 prototype is experimental. See [which discs work](docs/notes/discs.md) and the
> [extra build step for PlayStation 2 and Xbox movies](docs/notes/ffmpeg.md).

**Vexxed** aims to bring **Vexx** (Acclaim Studios Austin, 2003) to modern computers as a real native
program. It is not an emulator, and it does not run the GameCube code: the game is written again as clean and
fast C++, after the original code that Vexx Decompiled recovered, and compared with it so that it plays the same.

---

## How it works

| Part | What it does |
|---|---|
| **[Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled)** | The game's source code, recovered from the GameCube version |
| **Vexxed** (this repository) | A clean and fast version of that code for modern computers, with what a PC game needs |
| **[Aurora](https://github.com/encounter/aurora)** | Stands in for the GameCube's system software: graphics, window, controllers, saves and disc access |
| **Your copy of the game** | Supplies the levels, models, sound and movies |

Aurora draws with Direct3D 12 or Vulkan on Windows, Vulkan on Linux and Android, and Metal on macOS.

## Requirements

| What | Notes |
|---|---|
| CMake 3.25+ | `brew install cmake` on macOS |
| Ninja | `brew install ninja` on macOS |
| A C++20 compiler | Xcode 26 or later (or its Command Line Tools) on macOS, Visual Studio 2022 on Windows, recent Clang or GCC on Linux |
| Git | Aurora and Vexx Decompiled are submodules |
| Linux | OpenSSL development files for SHA-1 (`libssl-dev` on Debian and Ubuntu). The file picker uses a desktop portal or Zenity. You can also drag the image onto the window. |
| Internet access for the first build | Aurora's dependencies are downloaded while CMake configures the project |

The Android version needs other tools, which [its notes](docs/notes/android.md#what-it-needs) list.

First-run setup and gameplay have been tested on both Linux and macOS. Windows passed the automated startup check and still needs gameplay testing on a physical computer.

## Building

1. **Clone the repository with its submodules**

   ```bash
   git clone --recursive https://github.com/lester0310/Vexxed.git
   cd Vexxed
   ```

   If you already cloned it without `--recursive`, or after an update:

   ```bash
   git submodule update --init --recursive
   ```

2. **Configure and build**

   ```bash
   cmake --preset release
   cmake --build --preset release
   ```

   Use `debug` instead of `release` for a debug build. On Windows, run these from a
   *Developer PowerShell for VS 2022*.

3. **Run it**

   ```bash
   ./build/release/vexxed
   ```

   On first launch, click **Select Disc Image** and choose your GameCube, PlayStation 2 or Xbox disc
   image (RVZ, ISO, BIN). You can also drag the image onto the window.

   Setup checks the disc and copies only the files that the port reads into Vexxed's `game` folder, so you can play without
   the image afterwards. Allow **1.17 GB** of free space for the European GameCube disc. Other discs take about 0.1 to 1.1 GB. RVZ is tested for
   GameCube; other GameCube formats are not.

   On later launches the same command goes straight to the game. You can still pass a disc image or a game folder directly
   to bypass setup for that run, for example `./build/release/vexxed orig/rom.rvz` ([which discs work](docs/notes/discs.md)).

   | Option | What it does |
   |---|---|
   | `--texture NAME` | Shows another texture of the game |
   | `--text NAME` | Shows the texts of a file in the game's font, such as `data/text/german/mainmenu.txm` |
   | `--model NAME` | Shows a 3D model, turning slowly, such as `data/actors/jinx/jinx_model.atf` (Vexx) |
   | `--level NAME` | Shows a level, turning slowly, such as `data/levels/world2/final/daggercrag/daggercrag.atr` |
   | `--hour H` | Shows the level of `--level` at this time of day, from 0 to 24 ([notes](docs/notes/sky.md)) |
   | `--play` | Lets you move Vexx through the level of `--level`, with its music |
   | `--menu NAME` | Opens this menu instead of the beginning of the game; `-` opens none ([notes](docs/notes/menus.md)) |
   | `--saves FOLDER` | Keeps the saved games in this folder |
   | `--sound NAME` | Plays this sound of the game, by name or number, instead of the music ([notes](docs/notes/sound.md)) |
   | `--movie NAME` | Plays a movie of the game, such as `Cine1`. Enter, Space or Start skips it ([notes](docs/notes/movies.md)) |
   | `--language NAME` | Of the menus, and of the speech in the movie: English, French, German, Italian or Spanish |
   | `--mod FOLDER` | Uses the files in this folder instead of those on the disc. Can be given more than once ([notes](docs/notes/mods.md)) |
   | `--no-mods` | Leaves out all mods |
   | `--god`, `--fly` | Starts with this cheat: enemies, fire and lava do not hurt Vexx, or he may fly |
   | `--silent` | Plays no sound |
   | `--headless` | Opens no window and plays no sound, for tests while you use the computer. Use it with `--screenshot` or `--frames` |
   | `--no-bars` | Hides the dark bars of scenes, for a video |
   | `--inside` | Looks around the level from where Vexx stands |
   | `--times` | Shows what each part of a frame costs, like the key F ([notes](docs/notes/frame-times.md)) |
   | `--benchmark` | Lets Vexx run a fixed way through the level of `--level`, and prints these times |
   | `--collision` | Shows what is solid in the level: green is flat, orange is steep, blue is seen from below, pink is slippery |
   | `--turn DEGREES` | Turns the model or level by this angle at the start. At 0, characters look at you |
   | `--turn-speed N` | Turns it by this many degrees per second, normally 30 |
   | `--animation NAME` | Moves the character of `--model`, such as `data/actors/jinx/animations/jinx_walk.anm` |
   | `--expression NAME` | Shows this facial expression on the character of `--model` ([notes](docs/notes/facial-expressions.md)) |
   | `--effect NAME` | Shows a particle effect again and again, such as `glows/latern_glow.eff` ([notes](docs/notes/particles.md)) |
   | `--window W,H` | Size of the window, instead of the one from the options. A wide one, such as `1280,720`, shows more at the sides |
   | `--height N` | Draws with this many lines, such as 2160 for 4K, whatever the size of the window |
   | `--from X,Y,Z,DEGREES` | Vexx starts with his feet here in the level. The key left of 1 (or F3) shows these numbers on screen while you play |
   | `--entrance NAME` | Vexx starts at the object with this name, as if he came from another level |
   | `--value FILE,N,VALUE` | Sets a value of the saved game at the start: `game,69,1` allows the stone power in Dragonsreach ([notes](docs/notes/powers.md)) |
   | `--day SECONDS` | A whole day passes in this time |
   | `--input FILE` | Plays the input in this file ([notes](docs/notes/recording.md)) |
   | `--path FILE` | Flies the camera along the points in this file ([notes](docs/notes/recording.md)) |
   | `--record FILE` | Writes every picture to a file or pipe, and the sound to `FILE.wav` ([notes](docs/notes/recording.md)) |
   | `--time SECONDS` | Starts the movements at this moment |
   | `--line N` | Starts with text number N |
   | `--screenshot FILE.bmp` | Saves the picture, then closes |
   | `--frames N` | Closes after N frames |

### Moving Vexx through a level

```bash
./build/release/vexxed orig/rom.rvz --level data/levels/world1/split/ac1/ac1.atr --play
```

| | Keyboard and mouse | Controller |
|---|---|---|
| Move | `W` `A` `S` `D` | Left stick |
| Walk slowly | `Shift` | Left stick, pushed a little |
| Jump | `Space` | `A` |
| Crouch | `Q` | `L` |
| Attack | `E` | `B` |
| Swim | `E` | `R` |
| Light the claws when the power is full, or put them out | `G` | `R` |
| Turn the camera | Mouse, or the arrow keys | Right stick |
| Put the camera behind Vexx | `Tab` | `R` |
| Look around through his eyes | `Z` | `X` |
| Back to the start | `R` | `Y` |
| Fly with the camera, or play again (not in a game started from the menus) | `P` | `Start` |
| Show the solid surfaces, or the level | `V` | |
| Let Vexx fly, or land, when this cheat is on | `N` | `L` and `R` |
| Then up and down; fast | `Space` and `Q`; `Shift` | `R` and `L`; `B` |
| Give Vexx the model of the movies, or his usual one | `J` | |
| Full screen, or a window | `F10` | |
| Show what each part of a frame costs | `F` | |

In a game that was started from the menus, `Esc`, `Enter` or `Start` opens the pause menu, which also leads to the inventory. "Settings" in the options, or `X` in the pause menu, opens the [graphics settings](docs/notes/graphics-settings.md). `L` and `R` (`Q` and `E`) go from there to the controls, the cheats and the [mods](#mods).

The table shows the GameCube layout and the keys as they are at first; the controls page changes the keys of the actions. With the "Modern" layout in the controls, `X` attacks, `B` also crouches, `Y` looks around and `Z` goes back to the start. The same page sets the speed and direction of the camera, the dead zone of the sticks and the vibration.
Cheats are off at every start and are never saved.

`Esc` sets the mouse pointer free, and a click into the window catches it again.

Attack up to three times in a row for three slashes. Wait a little before the third, and it is a smash; hold the button
and it is a strong one. Crouch and attack is an uppercut, and attack in the air is a kick upwards. Crouch in the air,
well after the jump, for a blast. After a long fall, attack is a dive. Blows fill the power of the claws: when it is full,
light them, and attack throws fire. All enemies fight back: he has a health of six, and bounces off if he lands on a head
([attacks](docs/notes/attacks.md), [enemies](docs/notes/creatures.md)).

At a few places he gets a power for a short time: as stone he runs fast and nothing hurts him, with wings he glides, and in the
water he can swim like a fish ([notes](docs/notes/powers.md)).

Hold the jump button to jump higher. A second jump right after landing is higher still. While crouching, he jumps
highest. To jump far, press crouch and jump while running.
Jump at a steep wall while pushing the stick to it, and he holds on for a moment: jump again to leap off it.
Some edges are ledges: he grabs them when he falls past. Move left or right along them, jump to pull himself up, or pull
back and jump to drop.
Some walls can be climbed: jump at one and he holds on. Move to climb, pull back to slide down, and jump with a direction
to leap along the wall, or without one to leap off. Under bars he moves hand over hand, and jump lets go. He grabs a pole
by coming near: climb up or down, turn around it, and jump off ([notes](docs/notes/climbing.md)).
In water, press swim again and again to move at the surface, and crouch to dive. Under water, hold swim to go where he
looks; the stick steers him like an airplane, so forward is down and back is up. Jump out at the surface, swim against a
steep shore to leap onto it, or just walk out. After about a minute without air he drowns ([notes](docs/notes/swimming.md)).

### Flying through a level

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

### Touch

On Android, and on a computer with a touchscreen after the first touch, there are buttons on the screen. A stick appears where the left
thumb comes down, and a finger on the right half turns the camera. The letters on the buttons are those of a GameCube controller. In the menus, tap
an entry to choose it, and a volume where you want it. A controller or a keyboard hides the buttons; the setting is under **Controls**.

## Changing the disc

In the options, "Change Disc" starts the setup screen again. The installed copy is replaced only once the new one is complete, and the
saved games are copied into `backups` in the game's data folder first. A game started with a path on the command line has no such entry, and neither has the Android app.

## Packaging

```bash
python3 tools/package_game.py
```

Build first. On macOS this puts `Vexxed.app`, with the libraries that it loads inside, into a `.dmg` in `build/packages`; on Windows it
makes a `.zip`, and on Linux an `.AppImage` (give the path of `appimagetool` with `--appimagetool`). On GitHub, the workflow
[**Package Vexxed**](https://github.com/lester0310/Vexxed/actions/workflows/package-game.yml) builds all three on request.
It attaches packages to the run and starts each app for 20 seconds without a disc. Check the setup screenshots and
[try the packages with a disc](docs/notes/next-steps.md) before publishing a release.

The macOS app runs on the version of macOS that built it or newer. It is not notarized, so a Mac asks before it opens it.
All three package builds require FFmpeg for PlayStation 2 and Xbox movies. Dawn and nod come to the build
without license files, so theirs are kept in `assets/licenses`.

### Android

```bash
tools/build_ffmpeg.sh android  # for the movies of the PlayStation 2 and Xbox; needs ANDROID_HOME
cd android
./gradlew :app:assembleRelease
```

This needs JDK 21, the Android SDK and NDK, and Rust ([versions, installation and what is different](docs/notes/android.md)). The app
is for Android 10 or later on 64-bit ARM, and has no game files inside: it asks for your disc image at the first start. The workflow
[**Android**](https://github.com/lester0310/Vexxed/actions/workflows/android.yml) builds it for each change and attaches it to the run.

> [!WARNING]
> Uninstalling the app deletes its saved games, mods and the installed game. An update must have the same [signing key](docs/notes/android.md#the-key) as the
> app that is there.

### Linux desktop integration

The AppImage runs in place. A normal launch leaves your desktop settings alone. To add Vexxed to your
application menu and dock, keep the AppImage where you want it and run the following command from that
folder. Substitute the filename of your verified build.

```bash
./Vexxed-0.1.0-alpha-Linux-x86_64.AppImage --install-desktop
```

Launch **Vexxed** from the application menu. If you move or rename the AppImage, repeat the command at
its new location. To remove the launcher and icon, run

```bash
./Vexxed-0.1.0-alpha-Linux-x86_64.AppImage --uninstall-desktop
```

Both commands use Python 3 and apply only to your account. They leave the AppImage, game data, settings,
mods and saves in place. On GNOME, the installer also uses `gio` to set the file icon when the desktop
supports custom icons. On Ubuntu 26.10, we verified the Vexxed icon in both the file manager and the dock.
Other file managers may show a generic icon. Playing requires neither Python nor
desktop integration.

## Mods

A mod replaces models and textures of the game with new ones. Your disc image and the installed game are never changed: switch a mod off, and
the game shows its own files again.

### Using a mod

1. Start the game and choose **Mods** in the main menu. The page is also a tab beside the graphics settings: `L` and `R` (`Q` and `E`) lead to it.
2. Choose **Import a .zip file...** or **Import a folder...**, or drop either one on the window while the page is open.
3. Go on playing. The mod loads **when the next level begins**, without a new start of the game.

| On a mod in the list | Keyboard | Controller |
|---|---|---|
| Switch it on or off | `Enter` or `Space` | `A` |
| Move it up. Where two mods change the same thing, the upper one counts | `Y` | `Y` |
| Delete it from the computer | `X`, twice | `X`, twice |

The game checks each model and picture during the import. It says if some cannot be used, and shows its own there. If the mod is there already, it
asks before it replaces it.

The mods are in the folder `mods`, next to the installed `game` folder ([where that is](#looking-at-the-games-files)). `--no-mods` starts the game
without them, and `--mod FOLDER` adds one from elsewhere.

### Making a mod

Give each file the path and the name of the original, with the other ending, and pack the folder as a `.zip`:

```
Enhanced 3D Models/
  mod.txt
  data/
    actors/
      jinx/
        jinx_model.glb                 instead of jinx_model.atf: Vexx, as you play him
      creatures/
        puggle/
          puggle_new_model.glb         instead of puggle_new_model.atf
```

`mod.txt` is optional, and says what the menu shows:

```
name Enhanced 3D Models
author Your Name
description New models for Vexx and the Puggles
```

| What | Format | Takes the place of |
|---|---|---|
| Models and characters | `.glb` (glTF 2.0 Binary), for example from Blender | `.atf`, `.mtf` |
| Textures of models, levels and effects | `.png` | `.tgax` |
| A model for things that are only effects, such as the shards | `.glb` at the path of their `.atr` file ([notes](docs/notes/mods.md#your-own-models-glb)) | Those effects |
| Other files, such as levels, effects and menus | The game's own format | The same file |

Sounds, music and movies cannot be replaced. **[Making a mod](docs/notes/modding-guide.md)** goes through it step by step.

- **To find a name and to start from the original**, use [Vexxed Explorer](docs/notes/explorer.md): select a model, click **Export GLB...**, change it in
  Blender, and click **Import GLB...** to see it.
- Characters keep the skeleton, the animations and the expressions of the game, so do not rename the bones. What Vexx bumps into does not change either.
- Vexx has two models with the same bones: `jinx/jinx_model`, which you play, and `cinema_actors/cinema_vexx/cinema_vexx_model` in the scenes of the
  game. To change him everywhere, put the same `.glb` in both places. The five movies are finished films, so they stay as they are.
- This checks a whole mod, and says why a file cannot be used: `./build/release/vexxed-files "$game" check-mod FOLDER`

[The notes about mods](docs/notes/mods.md) explain materials, bones, limits, and what does not work. Models and textures that come from the game belong
to its owners: do not add them to this repository.

## Looking at the game's files

From a European GameCube disc (`GJXP51`), Vexxed installs **six files**; [other discs](docs/notes/game-folder.md#other-discs) have their own. The paths and capitalization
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
| Android | `/sdcard/Android/data/dev.vexxed.app/files/game` |

Setup compares the **unpacked disc** with SHA-1 `35f69444fd214b865752a7f8fa7dd351f24fc773`.
A mismatch shows a warning and setup continues for `GJXP51`. Vexxed reads the archive in place and
zeros one unused private entry while copying it. The installed archive therefore has a different checksum.
Setup checks the remaining entries and all five movies before renaming `game.partial` to `game`.
Your image stays untouched and you can play without it. See the [verification details](docs/notes/game-folder.md).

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

You can also substitute the path to your disc image, [of any console](docs/notes/discs.md), for the folder. The `extract` command exports loose
files for inspection. The `gltf` command saves a character with its bones and
the named animations for Blender, or a level with its objects (without the sky). Blender shows a level without the game's
light, because glTF has no place for it; the game's texture layers are in the custom properties of each material. The `import` command
puts a model from Blender into the folder of a mod ([notes](docs/notes/mods.md)). To install the game, launch `vexxed` without a path.

For a graphical browser with 3D model, level, animation and facial expression previews plus single and batch `.glb` export, and import of your own models, run `vexxed-explorer` (see [docs/notes/explorer.md](docs/notes/explorer.md)).

The extracted files belong to the game's owners. Do not share them or add them to this repository.

## Project layout

| Path | What it holds |
|---|---|
| `src/` | The port's own code |
| `src/app/` | Starts the program, reads its options and runs each frame |
| `src/scene/` | Brings a level to life: what Vexx picks up and reacts to, its scenes, small games, camera and drawing |
| `src/mods/` | Imports mods and lays them over the files of the game |
| `src/installer/` | First-run disc selection, extraction and verification |
| `src/files/` | Reads the disc image, the game's `.tre` archives, textures, fonts, texts, models, animations, facial expressions, levels, collision, sounds, particle effects, trails, and the links that say what reacts to what |
| `src/audio/` | Chooses, mixes and plays the sounds |
| `src/movies/` | Reads and plays the movies |
| `src/menu/` | Shows the menus and the display with health and hearts, and saves and loads games |
| `src/animation/` | Moves the bones, faces and vertices of the characters |
| `src/particles/` | Moves the particles of an effect and the trails behind them |
| `src/game/` | Runs the links of a level: doors, machines, pickups, scenes and their cameras, the hub, and the small games |
| `src/creatures/` | What the enemies and bosses do |
| `src/collision/` | Finds out what is solid in a level and where something hits it |
| `src/player/` | How Vexx moves and attacks, his powers, which animations he shows, and which sounds he makes |
| `src/input/` | Reads the keyboard, the mouse, controllers and fingers |
| `src/video/` | Draws pictures, text, models, levels and effects, follows Vexx with the camera, and saves screenshots |
| `android/` | The project for Gradle that builds the Android version ([notes](docs/notes/android.md)) |
| `src/tools/` | `vexxed-files`, the tool for looking at the game's files, and `vexxed-compare`, which runs the original code against the port |
| `src/explorer/` | `vexxed-explorer`, the graphical model, animation and level browser and Blender exporter ([guide](docs/notes/explorer.md)) |
| `src/editor/` | `vexxed-editor`, the level editor ([guide](docs/notes/editor.md)) |
| `assets/` | The icons, and the license files of Dawn and nod |
| `orig/` | Your own disc image (ignored by Git) |
| `extern/aurora/` | Aurora, as a Git submodule |
| `extern/vexx-decompiled/` | Vexx Decompiled, as a Git submodule. The port follows it, and is compared with it |
| `src/game_code/` | Runs the original code next to the port's, to compare them. Only with the build option `VEXXED_GAME_CODE` |
| `CMakeLists.txt`, `CMakePresets.json` | Build configuration |
| `docs/index.html` | The website, for GitHub Pages. Its figures are generated |
| `docs/dashboard.html` | Progress dashboard (generated) |
| `docs/progress/tasks.toml` | The port's milestones and tasks |
| `docs/PORTING-PROGRESS.md` | What is ported from the original code and what is not, part by part |
| `docs/FUNCTIONS.md`, `docs/progress/functions/` | Every function of the original game, and what the port has of it |
| `docs/notes/next-steps.md` | Test release checklist and remaining gameplay checks |
| `docs/notes/` | Findings, such as the original's cheats and the first trial with the game's code |
| `tools/` | Dashboard generator, the list of functions, packaging, the key and the check of the Android app, the build of FFmpeg, a comparison of the speed of the original code and the port, and a count of the game code that compiles for 64-bit computers |
| `tests/` | Tests of the port and of the dashboard |
| `.github/workflows/` | Automatic builds for Windows, Linux, macOS and Android, and packaging that is started by hand |

## Progress

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/progress/milestones-dark.svg">
  <img src="docs/images/progress/milestones-light.svg" alt="Progress of each milestone, and how ready the source code of Vexx Decompiled is" width="100%">
</picture>

<!-- progress:start (generated by tools/generate_dashboard.py; edits here are overwritten) -->
Updated 2026-12-30, from [`tasks.toml`](docs/progress/tasks.toml):

| # | Milestone | Goal | Tasks done |
|---:|---|---|---:|
| 1 | Project setup | A window opens on Windows, Linux and macOS. | 6 / 7 |
| 2 | Prepare the game code | The original code is complete, and what the port makes of it can be compared and measured. | 7 / 7 |
| 3 | Read the game's files | The game loads its files from a disc image that the player chooses. | 4 / 4 |
| 4 | Title screen | The game starts and shows its title screen and menus. | 3 / 4 |
| 5 | First level playable | One level can be played from start to finish. | 14 / 16 |
| 6 | Port and compare functions | Implement or replace the required functions and compare their behavior with the original. | 14 / 15 |
| 7 | The whole game | The game can be finished, with sound, saves and movies. | 6 / 8 |
| 8 | **Polish and release** (now) | Test the packages and publish a build for Windows, Linux and macOS. | 4 / 5 |
| 9 | Android version | The game can be installed and played on an Android phone, by touch or with a controller. | 2 / 4 |
| 10 | Level editor | Players can change the levels of the game and make worlds of their own. | 0 / 2 |

A task counts only when all of it is finished. The [list of functions](docs/FUNCTIONS.md) shows more. Of 5,176 functions of the original game that a port needs,
**5,176 are written or replaced, 0 are partly written, 0 are missing, and 0 were not checked yet**.
These figures track implementation. Playing through the game and comparing it with the original are separate checks.

The port also depends on [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled). On 2026-12-27, 100% of its code matched the original,
100% of its functions had a name, and 100% of the data was defined in the source.
<!-- progress:end -->

The [progress dashboard](docs/dashboard.html) lists every task, with filters and a history that you can play back. Download the
repository and open the file in a browser.

**To update the progress:** edit [`docs/progress/tasks.toml`](docs/progress/tasks.toml), then run this
(Python 3.11 or later). It rewrites the dashboard, the pictures and the table above.
After a change in the [list of functions](docs/FUNCTIONS.md), run `python3 tools/list_functions.py` first.

```bash
python3 tools/generate_dashboard.py
```

Add `--decomp <folder>` to also read the latest figures from your copy of Vexx Decompiled.

## Contributing

- For **the game's original code**, such as function names, matching and data, go to
  [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled).
- For **the port**, such as platform support, graphics, sound and new features, this is the right place.

Never add game files, or anything extracted from them, to an issue or a pull request.

## Credits

Vexxed would not be possible without:

- **[Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled)**, the decompilation that this port is built from, and
  **[Alex Westgarth's vexx-decomp](https://github.com/alexwestgarth/vexx-decomp)**, whose groundwork it continues.
- **[Aurora](https://github.com/encounter/aurora)** by Luke Street and its contributors, the GameCube compatibility layer.
- **[Dusklight](https://github.com/TwilitRealm/dusklight)**, the *Twilight Princess* port that showed how well
  a decompilation and Aurora work together.
- **Acclaim Studios Austin**, who made *Vexx*.

## License

The original work in this repository is released under the [MIT License](LICENSE). This does not cover
*Vexx* itself, its assets or its trademarks, which belong to their respective owners. Third-party
libraries keep their own licenses. A build with the [movies of the PlayStation 2 and Xbox](docs/notes/ffmpeg.md) contains parts of
[FFmpeg](https://ffmpeg.org), which are under the LGPL 2.1.

The picture at the top is AI-generated fan art, not artwork from the game. It shows a character from *Vexx*,
so the MIT License does not cover it either.

Vexxed is an unofficial fan project. It is not affiliated with or endorsed by the owners of *Vexx*.
