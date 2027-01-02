# Developing Vexxed

How Vexxed is built, tested and compared with the original game. Players find everything they need in the [README](README.md).

![Progress](https://img.shields.io/badge/Original%20functions%20covered-5,179%20%2F%205,179-2ea44f?style=flat-square)
![Language](https://img.shields.io/badge/Language-C%2B%2B20-00599c?style=flat-square&logo=cplusplus&logoColor=white)
[![Build](https://github.com/lester0310/Vexxed/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/lester0310/Vexxed/actions/workflows/build.yml)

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
| Scenes in levels of the game: moves, attacks, swimming, climbing | `tests/scenes/` | 29 |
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
| `src/explorer/` | `vexxplorer`, the graphical model, animation and level browser and Blender exporter ([guide](docs/notes/vexxplorer.md)). Like the game, it writes [logs](docs/notes/logs.md) |
| `src/editor/` | `vexxed-editor`, the level editor ([guide](docs/notes/editor.md)). Like the game, it writes [logs](docs/notes/logs.md) |
| `assets/` | The icons, and the license files of Dawn and nod |
| `orig/` | Your own disc image (ignored by Git) |
| `extern/aurora/` | Aurora, as a Git submodule |
| `extern/vexx-decompiled/` | Vexx Decompiled, as a Git submodule. The port follows it, and is compared with it |
| `src/game_code/` | Runs the original code next to the port's, to compare them. Only with the build option `VEXXED_GAME_CODE` |
| `CMakeLists.txt`, `CMakePresets.json` | Build configuration |
| `docs/index.html` | A website, which is not online yet. Its figures are generated |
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

The progress dashboard, [`docs/dashboard.html`](docs/dashboard.html), shows every task, with a history that you can play back.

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

A task counts only when all of it is finished. The [list of functions](docs/FUNCTIONS.md) shows more. Of 5,179 functions of the original game that a port needs,
**5,179 are written or replaced, 0 are partly written, 0 are missing, and 0 were not checked yet**.
These figures track implementation. Playing through the game and comparing it with the original are separate checks.

The port also depends on [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled). On 2026-12-27, 100% of its code matched the original,
100% of its functions had a name, and 100% of the data was defined in the source.
<!-- progress:end -->

</details>

## Releases

The [release checklist](docs/notes/next-steps.md) lists the checks for each build and for the packages.

## Contributing

Bug reports, tests on other computers and phones, and code are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) says how.

Never add game files, or anything extracted from them, to an issue or a pull request.
