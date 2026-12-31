# Mods (loose-file overlay)

**Vexxed** supports loading loose replacement or new files from mod folders alongside the GameCube disc image, without modifying the disc.
The sounds, music and movies of the game cannot be replaced. A [new world](#custom-worlds) can bring music of its own. To make a mod, start with [the modding guide](modding-guide.md).

## The Mods menu

**Mods** in the main menu opens the page. It is also a tab of the page with the graphics settings, so L and R reach it from **Options → Settings** and from **Settings** in the pause menu.

- **Import a .zip file...** and **Import a folder...** copy a mod into the folder `mods`. While the page is open, you can also drop a file or a folder on the window. The original stays where it is.
- A switches a mod on or off. Y moves it up: where two mods change the same thing, the upper one counts. X, pressed twice, deletes it from the computer.
- If the mod is there already, the game asks before it replaces it.
- **A change shows when the next level begins.** The game does not need a new start. Only what it reads once at its start, such as the picture for loading, waits until then.
- After an import, the page says how many models and pictures the game cannot use. The reasons are in the terminal, and `check-mod` (below) prints them, too.

The game disc does not change: it is only read. Switch a mod off, and the game shows its own models again.

### A `.zip` for others

Pack one folder that has `data/` in it, and best a `mod.txt`:

```
Enhanced 3D Models/
  mod.txt
  data/
    actors/
      jinx/
        jinx_model.glb
```

The folder around it may be missing, or there may be several around it. Capital letters become small ones. Only `mod.txt` and what is in `data/` are copied. One `.zip` holds one mod. Passwords, zip64 and other formats (`.rar`, `.7z`) do not work.

## Custom worlds

A world that somebody has made is a mod like any other. If one is on, **Custom worlds** is in the main menu, above Mods, and **Worlds** is a tab of the page.

- A starts the world. The row shows how many of its hearts Vexx has. X, pressed twice, erases what he has reached there.
- **Worlds can lead to each other** and to the levels of the game, through an arch from the [level editor](editor.md#paths-puzzles-portals-and-bosses).
- **Each world has a saved game of its own**, `saves/worlds/NAME.txt`. The four games of the adventure stay as they are. A heart is saved at once, without a question.
- After a heart, the world begins again if there are more to find. After the last one, and with **Quit**, the page comes back. The see-through heart that he has already leads there, too.
- The page is only offered in the main menu, not while Vexx plays: a game that is not saved would be lost.
- The diary in the pause menu still shows the names and riddles of Timberdale.

The folder is `data/levels/custom/NAME/` with `NAME.atr` in it. `VEXXED_TITLE` in its variables is the name that players see. The [level editor](editor.md) makes such worlds. The other
variables that the port adds, all optional:

| Variable | What it is |
|---|---|
| `VEXXED_LOWEST` | Below this height Vexx dies |
| `VEXXED_HOUR` | The hour of the day at the start, from 0 to 24 |
| `VEXXED_DAY` | The seconds of a whole day. 0: the time stands still |
| `VEXXED_MUSIC` | A `.wav` file in the folder of the world: 16, 24 or 32 bits, mono or stereo. It repeats |

`picture.png` in the same folder is shown on the page of the worlds.

## Changes to a level

A mod can hold the whole list of a level (`.ati`), or only its changes: `ac1.ati.changes` in the place of `ac1.ati`. The level editor writes these. They do not have the
rest of the level, so they are small, and several mods can change the same level.

- Where two mods change the same part of an object, the upper one counts. The page of the mods names the other mod, the object and the level.
- If a mod replaces the whole list, the changes of the mods below it do not count.
- They fit one edition of the game: the file has a checksum of the original list. With another one, the level stays as it is, and the terminal says so.
- A heart that a mod adds to a level of the game is saved with the game, as number 101 to 999. The doors of the hub count it, too.

## Folder layout

You can also place the files yourself, without the menu. Each mod has its own folder under `mods/` next to `settings.txt` and `saves/`:

```
mods/
  01-my-textures/
    mod.txt
    data/
      textures/
        environment/
          ...
  02-custom-effects/
    data/
      particle/
        jinx/
          creature_death/
            blood_ball.eff
```

All paths inside a mod folder should be **lowercase** and mirror the game's `data/` tree. Both `/` and `\` lookups from the game resolve cleanly, and `..` / drive-prefix path traversal is rejected.

## Optional `mod.txt`

```
name My Texture Pack
author Your Name
description Higher-resolution textures
enabled true
```

Set `enabled false` (or `0`, `off`, `no`) to keep a mod installed without loading it.

## Priority & CLI options

- The Mods menu keeps its order in `mods/order.txt`, the strongest first. Folders that are not in it are stronger than those that are; among them, **later names override earlier ones**. Without this file, all folders go by their names. All mods override the disc.
- A folder whose name starts with `.` is not a mod.
- `--mod <folder>` (repeatable): load additional mod folder(s) with higher priority than auto-discovered ones.
- `--no-mods`: skip loading any mods for this run (automatic for `--benchmark`).

Both level assets and menu assets share the same mod overlay.

## Your own models (`.glb`)

A `.glb` file (glTF 2.0 Binary) can take the place of any `.atf` or `.mtf` model. The shortest way:

1. In **Vexxed Explorer**, select the model and click **Export GLB...**.
2. Change it in Blender, and export it as **glTF Binary (.glb)**, with **Compression** off. For a character, export the armature together with the mesh.
3. Back in the Explorer, with the same model selected, click **Import GLB...** or drop the file on the window.

The Explorer checks the file, shows it, and puts a copy into `mods/my-models/`. The game shows it when the next level begins. **Show original** compares, and **Remove** deletes the copy.

The same without a window, where `$game` is the disc image and `mods/my-models` is the full path of that folder:

```bash
./build/release/vexxed-files "$game" import data/actors/jinx/jinx_model.atf vexx.glb mods/my-models
```

Without the last part, it only checks the file. This checks all models of a mod:

```bash
./build/release/vexxed-files "$game" check-mod mods/my-models
```

You can also place the files yourself, at the path of the original with the other ending:

| On the disc | In the mod |
|---|---|
| `data/actors/jinx/jinx_model.atf` | `data/actors/jinx/jinx_model.glb` |
| `data/actors/.../crate.mtf` | `data/actors/.../crate.glb` |
| `data/textures/.../wall.tgax` | `data/textures/.../wall.png` |

If a file cannot be used, the game says why in the terminal and shows its own model.

### Models for what has none

Some things are only effects in the game, such as the shards. A `.glb` at the path of their `.atr` file gives them a model, which takes
the place of all these effects: `data/actors/pickups/shards/shards.glb` for the shards that lie in the levels, and `shardsmoving.glb` beside it for those
that fly out of what Vexx breaks. A pickup turns once in four seconds and rises and sinks a little. All materials of such a file are new ones.

A mod that only wants another effect needs no model: `python3 tools/make_shard_mod.py` makes **Shard Burst** in `build/`, a folder and a `.zip`
to import, with a new `data/particle/pickups/shards/eksapicked.eff` for taking a shard.

### Materials

The game puts several pictures together where glTF knows one: baked light, details, reflections, moving pictures. So the **name** of a material matters:

- A material that keeps the name from the export (`material_0` for characters, `crate_0` for a model `crate`; `.001` at the end does not matter) keeps all of this. Only its picture and colour change, and only if you changed them.
- A material with another name is new, and has just the picture, the colour and the glow (Emission) from the file.
- To make a material reflect its surroundings, give it a custom property `vexxed_reflection` with the name of a picture. In Blender: Material
  properties > Custom Properties, of type String, and tick **Include > Custom Properties** when you export. The picture is a PNG or JPEG beside
  the `.glb` (such as `sky.png`), or one inside the file, by its name. Blender only puts pictures into the file that a material uses, so there
  it is usually the file beside it. The reflection is added on top, so dark parts of the picture do nothing. Other materials do not change.
- Where a solid material shines is in the opacity of its picture. If your picture has no opacity, that of the game stays.
- Alpha mode and "double-sided" come from the file. Pictures can be PNG or JPEG, inside the file or beside it. WebP does not work.
- For a fixed model with baked light, keep the second UV map. Without it, the model has no baked light, and there is a warning.
- Blender can lose the colours of the points. Where it did, they come from the game's own model.

### Characters

- The skeleton, the animations and the expressions stay those of the game. Bones are found by name, so do not rename them. What follows an unknown bone moves with the next known bone above it.
- Each point can follow three bones. If there are more, the three strongest count.
- The shape keys `face_1`, `face_2` and so on are the expressions.
- An object that is parented to a bone, such as a hat, becomes part of the character.

### Limits

- 40,000 triangles, and for characters 20,000 points (a point counts again at each seam). The largest model of the game has 32,000 triangles, and its largest character 9,000 points.
- A model that stands in many places costs that much each time. If there is too much to draw in one frame, the game leaves out the rest and says so once. See `src/video/draw_budget.hpp`.
- What Vexx bumps into does not change: the shapes for that still come from the disc.
- Draco and meshopt compression, `.gltf` files and animations in the file are not read.

## Your own textures (`.png`)

- They work for the textures of models, levels and effects. Pictures of the menus, the HUD and the loading screen need the game's own format, `.tgax`, because their size on the screen depends on the size of the picture.
- All usual kinds of PNG work. A side over 1024 gets smaller, the most that the graphics chip knows. If both sides are powers of two, the smaller sizes for far away are made too.
- Within one mod, `.png` wins over `.tgax`, and `.glb` over `.atf` and `.mtf`. Between mods, the stronger one wins, whatever the format.

## How the code does it

`src/mods/glb_parse` reads the file, `glb_materials` and `glb_skeleton` match it with the game's own model, and `glb_loader` builds the new one. `glb_files` finds, checks and installs files; the game, the Explorer and `vexxed-files` all use it. `load_model` reads each model and texture for the game: from a mod, or else from the disc.

`src/files/mods` reads the list, `mod.txt` and `order.txt`. `mod_import` copies a mod from a folder or a `.zip` (`zip_file`), and `mod_library` is what the menu works with: it imports in a thread of its own, in `mods/.import`, and moves the finished mod to its place. `src/menu/mods_page` has the rows, the buttons and the words of the page; `graphics_screen` draws it. `src/app/menu_part` opens the file window of the system.

`src/files/custom_worlds` finds the worlds, `src/menu/worlds_page` is their page, and `SavedGames::EnterWorld` keeps the values of the adventure aside. `src/files/level_changes` puts the changes of all mods into a list when the game reads it, and finds the mods that change the same object.

Not tried yet: the page on Windows and Linux. The reasons for a failed import are in English in all languages.
