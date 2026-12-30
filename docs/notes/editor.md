# Vexxed Level Editor

**Vexxed Level Editor** (`vexxed-editor`) changes the levels of your own copy of the game. It moves, adds and deletes enemies, pickups, platforms, triggers and
everything else that stands in a level, and makes a [mod](mods.md) of it. Your disc or installed game is only read.

```bash
cmake --build --preset release --target vexxed-editor vexxed
./build/release/vexxed-editor orig/rom.rvz
```

Without a path, it offers the installed game. **Play from here** needs `vexxed` in the same folder.

## In the window

| What | How |
|---|---|
| Look around | Drag on anything that is not selected, or drag with the right button |
| Fly | `W` `A` `S` `D`, `Q` down, `E` up, `Shift` faster. The wheel goes nearer; with the right button held it changes the speed |
| Touchpad | Pinch, or two fingers up and down: nearer and farther. Two fingers left and right: turn the camera |
| Select | Click, or use the list at the left. `Shift`: more than one. `F` or a double click in the list goes there |
| Move | Select it first, then drag it over the ground, or pull the handles. `1` move, `2` turn, `3` scale |
| Put on the ground | `G` |
| Add | Tab **Add**: drag a type into the level |
| Copy, delete | `Ctrl`/`Cmd`+`D`, `Delete` |
| Undo, redo | `Ctrl`/`Cmd`+`Z`, with `Shift` |
| Hide the lists | `L`, or the button **Lists**. The panel at the right is only there while something is selected |
| Save, play | `Ctrl`/`Cmd`+`S`, `Ctrl`/`Cmd`+`P` |

**View** has the grid, the steps for turning, and the marks for what cannot be seen in the game: triggers, cameras, paths, sounds. Marks behind something are faint.
What the game hides at the start, such as a heart that comes later, is half transparent.

The lists show a picture of each object. Objects with the same name get a number, in the order of the file, such as *Shard 12*.

Click on a point of a selected path to move only that point. An object on a path with fixed places takes its path along when it is moved.

## What to know

- **Copies of pickups:** the game remembers what was taken by *Saved in* and *Saved as number*. A copy has the same number until you change it.
- **Bosses** need the links and helpers around them. Alone, they stand there and do not fight.
- **Do not share an exported mod yet.** It has the whole list of objects of each changed level, and that comes from the game.
- A project (`.vexxedit`) only has your changes. It fits the edition of the game that it was made with.
- **If the game stops with an error** after **Play from here**, the editor shows the error. All that the game wrote is in `play/game.txt`, in the folder of the editor.
- While there are changes that are not saved, a copy is written every 30 seconds. After a crash, the editor offers it.

## How it works

- `files/text_document` reads and writes `.atr` and `.ati` files without a loss. `vexxed-files <disc> check` proves it for all files of a disc.
- `editor/level_document` has the objects of a level, their IDs, and undo. `editor/project` saves the changes and writes the mod.
- `editor/stage` gives each object alone to the level reader of the game, so that it stands where it stands in the game.
- `editor/session` is all that is open, `editor/view` the picture with the mouse, and `editor/window` and `editor/panels` the rest of the window.
- The world of a level, for its name in the list, comes from its links: they write item 52 of `game.hst`, or, in the big levels outside, item 109 for the music.
