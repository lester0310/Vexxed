<p align="center">
  <img src="docs/images/hero.jpg" alt="Vexx reaches forward with the Astani War Talons in front of two large glowing eyes." width="100%">
</p>

# Vexxed

*A native port of **Vexx** (2003) for Windows, Linux, macOS and Android*

![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20Linux%20%7C%20macOS%20%7C%20Android-6a5acd?style=flat-square)
[![Powered by Aurora](https://img.shields.io/badge/Powered%20by-Aurora-e8a33d?style=flat-square)](https://github.com/encounter/aurora)
[![License](https://img.shields.io/badge/License-MIT-lightgrey?style=flat-square)](LICENSE)

### **[DOWNLOAD](#download) | [FIRST START](#first-start) | [CONTROLS](#controls) | [ANDROID](#on-a-phone) | [MODS](#mods) | [TOOLS](#tools) | [HELP](#help) | [CREDITS](#credits)**

<p align="center">
  <a href="https://youtu.be/BOLLAWdfNJ8"><img src="docs/images/trailer.jpg" alt="Watch the trailer of Vexxed on YouTube: Vexx stands ready to fight, next to the logo of the game." width="70%"></a>
  <br>
  <b><a href="https://youtu.be/BOLLAWdfNJ8">Watch the trailer on YouTube</a></b> (55 seconds, 4K, with quick cuts and flashing lights)
</p>

**Vexxed** brings **Vexx** (Acclaim Studios Austin, 2003) to today's computers and phones. It is not an emulator: the game runs as a real
program for your system, so it starts fast, looks sharp and plays smoothly.

> [!IMPORTANT]
> **You need your own, legally obtained copy of Vexx.** Vexxed comes without the levels, models, textures, music and movies. It takes them
> from your disc image at the first start.

## What you get

- **The whole game:** all levels, enemies, bosses, small games, powers, menus, movies and music, with speech in five languages
- **A sharper picture:** wide screens up to 32:9, up to 4K, 30 to 240 frames per second or no limit, anti-aliasing and better shadows ([settings](docs/notes/graphics-settings.md))
- **Your controls:** keyboard and mouse with keys that you can change, controllers with vibration, and touch controls on a phone
- **Mods:** new models, textures, levels and whole worlds, imported from a `.zip` file in the menu ([more](#mods))
- **Tools:** a viewer for the models of the game, and a level editor for worlds of your own ([more](#tools))
- **Extras:** cheats, level select, and four save slots ([all extras](docs/notes/pc-port-features.md))

## Download

Get the file for your system from the **[releases page](https://github.com/lester0310/Vexxed/releases)**.

| System | File | Needs |
|---|---|---|
| Windows | `.zip`: unpack it and start `vexxed.exe` | 64-bit Windows, with Direct3D 12 or Vulkan |
| Linux | `.AppImage`: make it executable and start it | A 64-bit x86 computer with Vulkan. Tested on Ubuntu 26.10 |
| macOS | `.dmg`: drag Vexxed into Applications | A Mac with Apple silicon and macOS 26 or later |
| Android | `.apk`: open it and allow the installation | Android 10 or later on 64-bit ARM |

The release also has the [tools](#tools), **Vexxed Level Editor** and **Vexxplorer**, for Windows, Linux and macOS. You do not need them to play.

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

To use another disc later, choose **Change Disc** in the options. Your saved games are kept.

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

In a game that was started from the menus, `Esc`, `Enter` or `Start` opens the pause menu, which also leads to the inventory. "Settings" in the options or in the pause menu opens the [graphics settings](docs/notes/graphics-settings.md). `L` and `R` (`Q` and `E`) go from there to the keyboard (or the controller, while one is connected), the cheats and the [mods](#mods).

The table shows the "Consoles" layout and the keys as they are at first; the page "Keyboard" changes the keys of the actions. With the "Modern" layout on the page "Controller", `X` attacks, `B` also crouches, `Y` looks around and `Z` goes back to the start. The same page sets the dead zone of the sticks and the vibration. Only one of the two pages is there: "Controller" while a controller is connected, and else "Keyboard". Each has its own speed and direction of the camera. On a phone, all of this is on one page, "Controls".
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

## On a phone

<p align="center">
  <img src="docs/images/android-touch.jpg" alt="The training level on a phone: a stick under the left thumb, and round buttons with pictures of a jump, a slash and a crouch at the right. A light slides from Crouch to Jump, and a box at the top shows the same two pictures." width="100%">
</p>

On Android, the buttons are on the screen. A stick appears where your left thumb comes down, and a finger on the right half turns the camera.
The buttons show pictures of what Vexx can do right now, and change as he moves: the same button jumps on the ground and swims in the water.
A controller or a keyboard hides them.

The training level teaches each move for fingers, one step at a time. For a move with two buttons, such as the high jump, slide your thumb from one to the other in one stroke; a light on the buttons shows the way:

<p align="center">
  <img src="docs/images/android-lesson.jpg" alt="A lesson of the training level on a phone. It says: In one stroke, Crouch then Jump. Try it to get on top of this structure." width="100%">
</p>

In the menus, tap an entry to choose it. On a computer with a touchscreen, the buttons appear after the first touch.

## Mods

A mod brings new models, textures, levels or whole worlds into the game. Your disc image and the installed game are never changed: switch a mod off, and
the game shows its own files again.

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

Do you want to make one? **[Making a mod](docs/notes/modding-guide.md)** goes through it step by step.

## Tools

### Vexxplorer

<p align="center">
  <img src="docs/images/vexxplorer.jpg" alt="Vexxplorer shows the model of Vexx, with a list of all models at the left and his textures and animations at the right." width="100%">
</p>

**Vexxplorer** shows the models, animations and levels of your copy of the game. Export a model for Blender, change it, and import it again to see the
result: that is how a mod with new models begins. [The guide of Vexxplorer](docs/notes/vexxplorer.md) explains it.

### Vexxed Level Editor

<p align="center">
  <img src="docs/images/level-editor.jpg" alt="Vexxed Level Editor with Dragonreach open: the list of its enemies at the left, such as Puggles and Shadow Creeps, and the level with Vexx at the right." width="100%">
</p>

**Vexxed Level Editor** changes the levels of your copy of the game: enemies, pickups, platforms, paths, puzzles and boss arenas. It also makes
new worlds from maps that you built in Blender or a similar program. **Play from here** starts the game at once, and the result is a
[mod](#mods), so your copy of the game stays as it is. New worlds appear in the main menu under **Custom worlds**.
[The guide of the editor](docs/notes/editor.md) explains it.

## Your files

Saved games, settings, mods and the installed game are in one folder:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\Vexxed\Vexxed` |
| Linux | `${XDG_DATA_HOME:-$HOME/.local/share}/Vexxed/Vexxed` |
| macOS | `~/Library/Application Support/Vexxed/Vexxed` |
| Android | `/sdcard/Android/data/app.vexxed/files` |

`saves` has the saved games, `mods` the mods, `game` the files of the game and `logs` what Vexxed wrote down at its last starts ([notes](docs/notes/logs.md)). Copy `saves` to keep a backup. To remove everything, delete the folder.

## Help

- GameCube discs from outside Europe, and the final Xbox disc, should work but were not tested ([which discs work](docs/notes/discs.md)).
- Sounds, music and movies cannot be replaced by mods.
- Did something go wrong, or does the game differ from the original? Please [report it](https://github.com/lester0310/Vexxed/issues/new/choose), with
  your system, your disc and the version of Vexxed. Please attach the logs: *Options > Settings > Help > Save logs*, or the newest file from [`logs`](#your-files).

Never add game files, or anything taken from them, to a report.

## Credits

**Powered by [Aurora](https://github.com/encounter/aurora)**, by Luke Street and its contributors: it stands in for the GameCube's system software, and
draws the game on every system.

Vexxed would also not be possible without:

- **[Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled)**, which recovered the code of the game, and
  **[Alex Westgarth's vexx-decomp](https://github.com/alexwestgarth/vexx-decomp)**, whose groundwork it continues.
- **[Dusklight](https://github.com/TwilitRealm/dusklight)**, the *Twilight Princess* port that showed how well
  a decompilation and Aurora work together.
- **Acclaim Studios Austin**, who made *Vexx*.

Vexxed was made with the help of AI tools, and so was Vexx Decompiled.

Do you want to build Vexxed yourself, or help with it? See [DEVELOPMENT.md](DEVELOPMENT.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

## License

The original work in this repository is released under the [MIT License](LICENSE). This does not cover
*Vexx* itself, its assets or its trademarks, which belong to their respective owners. Third-party
libraries keep their own licenses. A build with the [movies of the PlayStation 2 and Xbox](docs/notes/ffmpeg.md) contains parts of
[FFmpeg](https://ffmpeg.org), which are under the LGPL 2.1.

Two pictures are not covered by the MIT License either: the one at the top is AI-generated fan art of a character from *Vexx*, and the background of
the setup screen (`src/installer/gate.png`) was provided by a member of the Vexx Discord server, who allowed its use in Vexxed.

The pictures on the touch buttons (`android/app/src/main/assets/touch-icons`) are not covered by it either: they were made for Vexxed from renders of
the models of *Vexx*, and heavily edited. The rights to the original designs belong to their owners.

Vexxed is an unofficial fan project. It is not affiliated with or endorsed by the owners of *Vexx*.
