# Making a mod

This guide takes a mod from the original file to a `.zip` that others can install. The rules for each format are in
[the notes about mods](mods.md).

## What a mod can change

A mod replaces files of the game. The disc and the installed game are never changed. It cannot add code or change how the port behaves.

| What | A mod can | With |
|---|---|---|
| Models and characters | Replace | `.glb` in place of `.atf` or `.mtf` |
| Textures of models, levels and effects | Replace | `.png` in place of `.tgax` |
| Menu, HUD and loading pictures | Replace, only in the game's format | `.tgax`. The port has no tool that writes it |
| Levels, effects, menus and other files of the game | Replace, only in the game's format | The same name. The port has no tool that writes these |
| Sounds and music | **No** | The game reads them past the mods. Only a [new world](mods.md#custom-worlds) can have music of its own |
| Movies | **No** | They lie on the disc itself |

Models and textures are the parts made for modding. The other files of the game can be swapped, for example one `.tgax` for another of the
game, but to make new ones you need your own tool. The formats are described at the top of `src/files/texture.hpp` (pictures) and
`src/files/compiled_text.hpp` (levels and settings).

## What you need

- A build of the port ([building](../../README.md#building)) and your own disc image. Below, `$game` is its path.
- For models: [Blender](https://www.blender.org/), and [Vexxed Explorer](explorer.md) or `vexxed-files`.
- For textures: any program that saves PNG.

```bash
game=orig/rom.rvz
```

## 1. Find the file

In **Vexxed Explorer**, select a model. The **Textures** section of the Details panel names the pictures that it uses.

On the command line:

```bash
./build/release/vexxed-files "$game" models jinx
```

```bash
./build/release/vexxed-files "$game" list .tgax
```

`list` and `extract` see only the files of the main archive whose name is known. Many textures exist only in the archives inside it, so for
those, look at the model in the Explorer.

```bash
./build/release/vexxed-files "$game" extract extracted jinx
```

## 2. Make the new file

A mod is a folder whose `data/` mirrors that of the game. Each file has the path of the original, in small letters, with the other ending:

```
my-mod/
  mod.txt
  data/
    actors/jinx/jinx_model.glb                                    for jinx_model.atf
    textures/creatures/maincharacters/jinx/jinx_color_nm.png      for jinx_color_nm.tgax
```

`mod.txt` is optional:

```
name My Mod
author Your Name
description What it changes
```

**A model.** Export it, edit it in Blender, and check it into your mod:

```bash
./build/release/vexxed-files "$game" gltf data/actors/jinx/jinx_model.atf vexx.glb
```

```bash
./build/release/vexxed-files "$game" import data/actors/jinx/jinx_model.atf vexx.glb my-mod
```

In Blender, export as **glTF Binary (.glb)** with **Compression** off, and for a character include the armature. Keep the names of the bones
and materials: [materials, characters and limits](mods.md#your-own-models-glb).

**A texture.** Save a PNG at the path of the original. The export of a model holds its pictures under the same names, so you can start from
those. See [your own textures](mods.md#your-own-textures-png).

## 3. Try it

Check every model and picture:

```bash
./build/release/vexxed-files "$game" check-mod my-mod
```

It reports a model that cannot be used, and a name that the game does not have. It does not look at other kinds of files.

Start the game with the mod, without installing it:

```bash
./build/release/vexxed "$game" --mod my-mod
```

To look at one model, turning:

```bash
./build/release/vexxed "$game" --mod my-mod --model data/actors/jinx/jinx_model.atf
```

The terminal says `Loaded mod:` with its name, and `mod:` with each model that it takes. A change to a file shows when the next level
begins. `--no-mods` starts without any mod, to compare.

Vexx has two models with the same bones: `jinx/jinx_model`, which you play, and `cinema_actors/cinema_vexx/cinema_vexx_model` in the scenes.
To change him everywhere, put your model in both places.

## 4. Share it

Zip the folder:

```bash
zip -r my-mod.zip my-mod
```

Players choose **Mods → Import a .zip file...**, or drop it on the window. Only `mod.txt` and `data/` are copied. One `.zip` holds one mod;
passwords, zip64, `.rar` and `.7z` do not work.

Do not put unchanged files of the game in your mod. They belong to its owners.

## If nothing changes

| Look at | Because |
|---|---|
| Is `Loaded mod:` in the terminal? | The mod is off in the menu or in `mod.txt`, or the game started with `--no-mods` |
| The path and the name, against the original | A file at a wrong path is ignored without a word. `check-mod` finds wrong names of models and pictures |
| Small letters | On Linux, `Data/Actors` is not `data/actors` |
| Another mod | Where two have the same file, the upper one in the menu counts |
| A `WARNING:` in the terminal | The game could not use the file, and says why |
| Has a level begun since the change? | A level that is open keeps what it loaded |

The mods of the menu are in the folder `mods` next to the installed `game` folder ([where that is](../../README.md#looking-at-the-games-files)).
With `--saves DIR`, it is the `mods` folder beside `DIR`.
