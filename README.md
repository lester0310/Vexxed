<p align="center">
  <img src="docs/images/hero.jpg" alt="Vexx reaches forward with the Astani War Talons in front of two large glowing eyes." width="100%">
</p>

# Vexxed

*A native port of **Vexx** (2003) for Windows, Linux, macOS and Android*

![Status](https://img.shields.io/badge/Status-Beta-2ea44f?style=flat-square)
![Progress](https://img.shields.io/badge/Original%20functions%20covered-5,176%20%2F%205,176-2ea44f?style=flat-square)
![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20Linux%20%7C%20macOS%20%7C%20Android-6a5acd?style=flat-square)
![Language](https://img.shields.io/badge/Language-C%2B%2B20-00599c?style=flat-square&logo=cplusplus&logoColor=white)
[![Build](https://github.com/lester0310/Vexxed/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/lester0310/Vexxed/actions/workflows/build.yml)
[![License](https://img.shields.io/badge/License-MIT-lightgrey?style=flat-square)](LICENSE)

### **[DOWNLOAD](#download) | [FIRST START](#first-start) | [CONTROLS](#controls) | [MODS](#mods) | [LEVEL EDITOR](#level-editor) | [KNOWN LIMITS](#known-limits) | [BUILDING](#building) | [CREDITS](#credits)**

<p align="center">
  <a href="https://youtu.be/BOLLAWdfNJ8"><img src="docs/images/trailer.jpg" alt="Watch the trailer of Vexxed on YouTube: Vexx stands ready to fight, next to the logo of the game." width="70%"></a>
  <br>
  <b><a href="https://youtu.be/BOLLAWdfNJ8">Watch the trailer on YouTube</a></b> (55 seconds, 4K, with quick cuts and flashing lights)
</p>

**Vexxed** brings **Vexx** (Acclaim Studios Austin, 2003) to today's computers and phones as a real native program. It is not an
emulator, and it does not run the GameCube code: the game is written again as clean and fast C++, after the original code that
[Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled) recovered.

> [!IMPORTANT]
> **You need your own, legally obtained copy of Vexx.** Vexxed comes without the levels, models, textures, music and movies. It takes them
> from your disc image at the first start.

## What you get

- **The whole game:** all levels, enemies, bosses, small games, powers, cameras, menus, movies and music, with speech in five languages
- **A sharper picture:** wide screens up to 32:9, up to 4K, 30 to 240 frames per second or no limit, anti-aliasing and better shadows ([settings](docs/notes/graphics-settings.md))
- **Your controls:** keyboard and mouse with keys that you can change, controllers with vibration, and touch controls on Android
- **Mods:** new models, textures, levels and whole worlds, imported from a `.zip` file in the menu ([more](#mods))
- **A level editor** for the levels of the game and for worlds of your own ([more](#level-editor))
- **Extras:** cheats, level select, and four save slots ([all extras](docs/notes/pc-port-features.md))

## Download

Get the file for your system from the **[releases page](https://github.com/lester0310/Vexxed/releases)**.

| System | File | Needs |
|---|---|---|
| Windows | `.zip`: unpack it and start `vexxed.exe` | 64-bit Windows, with Direct3D 12 or Vulkan |
| Linux | `.AppImage`: make it executable and start it | A 64-bit x86 computer with Vulkan. Tested on Ubuntu 26.10 |
| macOS | `.dmg`: drag Vexxed into Applications | A Mac with Apple silicon and macOS 26 or later |
| Android | `.apk`: open it and allow the installation | Android 10 or later on 64-bit ARM |

- **macOS** asks before it opens Vexxed the first time, because the app is not notarized by Apple. Allow it under
  *System Settings > Privacy & Security*.
- **Windows** may show a SmartScreen warning, because the program is not signed.
- **Linux:** [add Vexxed to your application menu](docs/notes/packaging.md#linux-desktop-integration) if you like.

> [!WARNING]
> On Android, uninstalling the app deletes its saved games, its mods and the installed game. Install a new version over the old one.

## First start

1. Start Vexxed and choose **Select Disc Image**. On a computer, you can also drag the image onto the window.
2. Choose your disc image. Setup checks it and copies only the files that Vexxed needs. Your image is not changed.
3. The game starts. From then on, you do not need the image.

| Disc | Formats | Free space |
|---|---|---|
| GameCube | RVZ. ISO should work, but was not tested | 1.17 GB for the European disc |
| PlayStation 2, Xbox | ISO, BIN | About 0.1 to 1.1 GB |

The European GameCube disc (`GJXP51`) is the best tested one. [Which discs work](docs/notes/discs.md) lists all of them, with their differences.

## Changing the disc

In the options, "Change Disc" starts the setup screen again. The installed copy is replaced only once the new one is complete, and the
saved games are copied into `backups` in the game's data folder first. A game started with a path on the command line has no such entry, and neither has the Android app.

## Your files

Saved games, settings, mods and the installed game are in one folder:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\Vexxed\Vexxed` |
| Linux | `${XDG_DATA_HOME:-$HOME/.local/share}/Vexxed/Vexxed` |
| macOS | `~/Library/Application Support/Vexxed/Vexxed` |
| Android | `/sdcard/Android/data/app.vexxed/files` |

`saves` has the saved games, `mods` the mods, `game` the files of the game and `logs` what Vexxed wrote down at its last starts ([notes](docs/notes/logs.md)). Copy `saves` to keep a backup. To remove everything, delete the folder.

## Controls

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
| Let Vexx fly, or land, when this cheat is on (on a touchscreen: the button with the wings) | `N` | `L` and `R` |
| Then up and down; fast | `Space` and `Q`; `Shift` | `R` and `L`; `B` |
| Give Vexx the model of the movies, or his usual one | `J` | |
| Full screen, or a window | `F10` | |

In a game that was started from the menus, `Esc`, `Enter` or `Start` opens the pause menu, which also leads to the inventory. "Settings" in the options or in the pause menu opens the [graphics settings](docs/notes/graphics-settings.md). `L` and `R` (`Q` and `E`) go from there to the controls, the cheats and the [mods](#mods).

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

### Touch

On Android, and on a computer with a touchscreen after the first touch, there are buttons on the screen. A stick appears where the left
thumb comes down, and a finger on the right half turns the camera. The letters on the buttons are those of a GameCube controller. In the menus, tap
an entry to choose it, and a volume where you want it. A controller or a keyboard hides the buttons; the setting is under **Controls**.

## Mods

A mod brings new models, textures, levels or whole worlds into the game. Your disc image and the installed game are never changed: switch a mod off, and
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

The mods are in the folder `mods`, next to the installed `game` folder ([where that is](#your-files)). `--no-mods` starts the game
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

- **To find a name and to start from the original**, use [Vexxplorer](docs/notes/vexxplorer.md): select a model, click **Export GLB...**, change it in
  Blender, and click **Import GLB...** to see it.
- Characters keep the skeleton, the animations and the expressions of the game, so do not rename the bones. What Vexx bumps into does not change either.
- Vexx has two models with the same bones: `jinx/jinx_model`, which you play, and `cinema_actors/cinema_vexx/cinema_vexx_model` in the scenes of the
  game. To change him everywhere, put the same `.glb` in both places. The five movies are finished films, so they stay as they are.
- This checks a whole mod, and says why a file cannot be used: `./build/release/vexxed-files "$game" check-mod FOLDER`

[The notes about mods](docs/notes/mods.md) explain materials, bones, limits, and what does not work. Models and textures that come from the game belong
to its owners: do not add them to this repository.

## Level editor

**Vexxed Level Editor** changes the levels of your own copy of the game: enemies, pickups, platforms, paths, puzzles and boss arenas. It also makes
new worlds from `.glb` maps that you built in Blender or a similar program. **Play from here** starts the game at once, and the result is a
[mod](#mods), so your copy of the game stays as it is. New worlds appear in the main menu under **Custom worlds**.

[The guide of the editor](docs/notes/editor.md) explains how to build it, and how to use it.

## Known limits

Vexxed is a **beta**. All 74 levels in which Vexx plays load, and the functions of the original that a port needs are written or replaced. Some things can still differ from the original:

- Not every one of the 81 hearts and every boss has a confirmed playthrough yet ([hearts](docs/notes/hearts.md)).
- The game follows the original code, and 46 short scenes are compared with the original frame by frame ([how](#compared-with-the-original)). What no scene covers can still differ, and a few differences are known and listed with their scene.
- GameCube discs from outside Europe, and the final Xbox disc, should work but were not tested.
- The keys of the keyboard can be changed one by one. Controllers have two layouts to choose from.
- Sounds, music and movies cannot be replaced by mods.

[What is ported](docs/PORTING-PROGRESS.md) names each known difference. Did you find another one? Please
[report it](https://github.com/lester0310/Vexxed/issues/new/choose), with your system, your disc and the version of Vexxed. After a crash, please attach the newest file from [`logs`](#your-files).

---

## How it works

| Part | What it does |
|---|---|
| **[Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled)** | The game's source code, recovered from the GameCube version |
| **Vexxed** (this repository) | A clean and fast version of that code, with what a modern game needs |
| **[Aurora](https://github.com/encounter/aurora)** | Stands in for the GameCube's system software: graphics, window, controllers, saves and disc access |
| **Your copy of the game** | Supplies the levels, models, sound and movies |

Aurora draws with Direct3D 12 or Vulkan on Windows, Vulkan on Linux and Android, and Metal on macOS.

### Compared with the original

The port is checked against the original game, which runs in the [Dolphin](https://dolphin-emu.org) emulator from your own disc. A scene is a start place and
a list of button presses. Both games play it, write down where Vexx is and what he does in every frame, and a tool says where they part.

| What | Where | How many |
|---|---|---|
| Scenes in levels of the game: moves, attacks, swimming, climbing | `tests/scenes/` | 28 |
| Scenes in a test level of our own, with one lane for each kind of ground | `tests/physics/` | 18 |

The test level is built by the level editor's code and loaded by both games. It has flat ground, slopes of 15 to 50 degrees, steps, walls, ledges and
gaps, and objects: a health, shards, a crate, a pole and an enemy. Scenes there also follow the objects, so a pickup that bounces or an enemy that is hit
is compared as well. A difference that is known and not fixed yet is written down in the folder of its scene.

```sh
python3 tools/compare_scene.py orig/rom.rvz            # the scenes in the game's levels
python3 tools/physics_level.py orig/rom.rvz build      # the test level, for the port and for Dolphin
python3 tools/physics_level.py orig/rom.rvz compare    # its scenes
```

The recordings of the original are in the repository, so the first command needs no emulator. Building the test level needs Dolphin, whose tool unpacks
the disc, and so does recording new scenes: see the [notes](docs/notes/compare.md).

## Building

| What | Notes |
|---|---|
| CMake 3.25+ and Ninja | `brew install cmake ninja` on macOS |
| A C++20 compiler | Xcode 26 or later (or its Command Line Tools) on macOS, Visual Studio 2022 on Windows, recent Clang or GCC on Linux |
| Git | Aurora and Vexx Decompiled are submodules |
| Linux | OpenSSL development files (`libssl-dev` on Debian and Ubuntu). The file picker uses a desktop portal or Zenity |
| Internet access for the first build | CMake downloads what Aurora needs |

```bash
git clone --recursive https://github.com/lester0310/Vexxed.git
cd Vexxed
tools/build_ffmpeg.sh   # only for the movies of PlayStation 2 and Xbox discs
cmake --preset release
cmake --build --preset release
./build/release/vexxed
```

After an update, run `git submodule update --init --recursive`. Use `debug` instead of `release` for a debug build. On Windows, use a
*Developer PowerShell for VS 2022*, and see [the notes about FFmpeg](docs/notes/ffmpeg.md) for its build.

- [Command line and tools](docs/notes/command-line.md): all options, and how to look at the game's files
- [Packaging](docs/notes/packaging.md): the `.zip`, `.AppImage` and `.dmg`
- [Android](docs/notes/android.md): what it needs, and how to build the app

### Project layout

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
| `src/tools/` | `vexxed-files`, the tool for looking at the game's files, `vexxed-compare`, which runs the original code against the port, and `vexxed-physics-level`, which writes the test level |
| `src/explorer/` | `vexxplorer`, the graphical model, animation and level browser and Blender exporter ([guide](docs/notes/vexxplorer.md)) |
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
| `docs/notes/next-steps.md` | Release checklist and the gameplay checks |
| `docs/notes/` | Findings, such as the original's cheats and the first trial with the game's code |
| `tools/` | Dashboard generator, the list of functions, packaging, the key and the check of the Android app, the build of FFmpeg, a comparison of the speed of the original code and the port, a count of the game code that compiles for 64-bit computers, and the comparison with the original game: recording it in Dolphin, comparing scenes, and the test level ([notes](docs/notes/compare.md)) |
| `tests/` | Tests of the port and of the dashboard. `tests/scenes/` and `tests/physics/` have the scenes that are compared with the original |
| `.github/workflows/` | Automatic builds for Windows, Linux, macOS and Android, and packaging that is started by hand |

## Progress

The [progress dashboard](https://lester0310.github.io/Vexxed/dashboard.html) shows every task, with a history that you can play back.

<details>
<summary><b>Milestones and figures</b></summary>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/progress/milestones-dark.svg">
  <img src="docs/images/progress/milestones-light.svg" alt="Progress of each milestone, and how ready the source code of Vexx Decompiled is" width="100%">
</picture>

<!-- progress:start (generated by tools/generate_dashboard.py; edits here are overwritten) -->
Updated 2026-12-30, from [`tasks.toml`](docs/progress/tasks.toml):

| # | Milestone | Goal | Tasks done |
|---:|---|---|---:|
| 1 | Project setup | A window opens on Windows, Linux and macOS. | 7 / 7 |
| 2 | Prepare the game code | The original code is complete, and what the port makes of it can be compared and measured. | 7 / 7 |
| 3 | Read the game's files | The game loads its files from a disc image that the player chooses. | 4 / 4 |
| 4 | Title screen | The game starts and shows its title screen and menus. | 3 / 4 |
| 5 | First level playable | One level can be played from start to finish. | 14 / 16 |
| 6 | Port and compare functions | Implement or replace the required functions and compare their behavior with the original. | 14 / 15 |
| 7 | The whole game | The game can be finished, with sound, saves and movies. | 6 / 8 |
| 8 | **Polish and release** (now) | Test the packages and publish a build for Windows, Linux and macOS. | 4 / 5 |
| 9 | Android version | The game can be installed and played on an Android phone, by touch or with a controller. | 2 / 4 |
| 10 | Level editor | Players can change the levels of the game and make worlds of their own. | 2 / 2 |

A task counts only when all of it is finished. The [list of functions](docs/FUNCTIONS.md) shows more. Of 5,176 functions of the original game that a port needs,
**5,176 are written or replaced, 0 are partly written, 0 are missing, and 0 were not checked yet**.
These figures track implementation. Playing through the game and comparing it with the original are separate checks.

The port also depends on [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled). On 2026-12-27, 100% of its code matched the original,
100% of its functions had a name, and 100% of the data was defined in the source.
<!-- progress:end -->

</details>

## Contributing

Bug reports, tests on other computers and phones, and code are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) says how.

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

Two pictures are not covered by the MIT License either: the one at the top is AI-generated fan art of a character from *Vexx*, and the background of
the setup screen (`src/installer/gate.png`) is artwork of the original game, which belongs to its owners.

Vexxed is an unofficial fan project. It is not affiliated with or endorsed by the owners of *Vexx*.
