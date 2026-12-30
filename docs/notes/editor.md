# Vexxed Level Editor

**Vexxed Level Editor** (`vexxed-editor`) changes the levels of your own copy of the game. It moves, adds and deletes enemies, pickups, platforms, triggers and
everything else that stands in a level, and makes new worlds from maps of your own. The result is a [mod](mods.md). Your disc or installed game is only read.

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

## New worlds

**File > New world from a map (.glb)...**, or drop the file on the window. Blender writes such files with *Export > glTF 2.0*. The map gets a start, a sky, light and
music, and the tab **World** has the rest:

| Part | What it does |
|---|---|
| Name | What players see in the menu |
| Map | Scale, turn and move it. *Show Vexx and his jumps* shows at the mouse how large he is, and how high and far he gets. *Read again* loads the file after you changed it |
| Start and goal | *Start here* puts Vexx in the middle of the picture. *Add the heart for six jars* also makes the link that shows it |
| Surfaces | *Paint with the mouse*: climbable, ledge, monkey bar, slippery, no wall jump, lava, not solid. `Shift` erases. *Find ledges* marks the ground above walls |
| Collision | The map itself is solid. If it has too many triangles for that, choose a simpler map that nobody sees |
| Sky, fog and music | Taken from any level of the game. *Vexx dies below* is the height where a fall ends |

The tab **Check** lists what is wrong: no start, too few jars or shards, links to nothing, objects inside walls or without ground. It also works for the levels of the
game, and then only looks at what you have changed.

- Only the front of a triangle is solid, as in the game. If Vexx falls through, use *Solid from both sides*, or turn the normals around in Blender.
- With one jump Vexx reaches a ledge up to 3.3 m high, and only where the ground above is painted as a ledge.
- The project remembers where the map is, not the map itself. If you give the project away, put the map beside it.
- Each heart has a place of its own in the saved game of the world. The editor chooses it at the export, and it stays the same when you change the world later.
- For 100 shards the game itself makes a heart where Vexx takes the last one. It needs no link. It appears when he steps out of the light, and he must jump for it.
- **Check** also says how much of what the game can draw in one picture your view needs. Fly to where you see the most: from 80% on there is a warning, and what does not fit is missing in the
  game too.
- Maps with more than 40,000 triangles are split into several models.
- To play an exported world, import its folder on the page **Mods** of the game, or a `.zip` of it. Then it is in **Custom worlds**, see [mods](mods.md#custom-worlds).
- *Play from here* begins without hearts each time.

## Paths, puzzles, portals and bosses

Select a platform and choose **Give it a path** at the right. It then goes 5 m up and back. Pull its points, or turn on *Add points with clicks*: each click adds a point on
the ground, or with `Shift` at the same height. At the right are the speed, the seconds and the pause of each point, and whether it goes there and back, round and round, or once.
*Show the movement* lets everything move in the picture.

The tab **Action** makes the rest. New things come where you look.

| Part | What it makes |
|---|---|
| Zones | A trigger zone, water, an updraft, a death zone, or a camera zone. The camera zone keeps the camera where yours is now, as long as Vexx is in it |
| Puzzle | **When**: Vexx jumps on a button, comes into a zone, defeats enemies, or collects things. **Then**: something opens, appears, disappears, or starts on its path. *Only for some time* makes a timed switch |
| Ways to other levels | An arch that leads to another world or to a level of the game, and entrances where the arches of others can lead |
| Bosses | The Sumo of Timberdale, the Mummy, or the Sumo of the Citadel, each with his ring, cameras, score and heart |

For a puzzle, select the enemies or pickups first and press *Use the selected* below **When**. Then select what should open or appear, and press the one below **Then**.

What no tool covers can be made by hand: **What happens when**, at the right, lists the links of the selected object. Each says *when* something happens, and which objects then do *what*.

- As in the game, a button only goes down when Vexx jumps on it. To walk over it is not enough.
- **A boss is many objects.** *Select the Sumo of Timberdale* selects all of them. Move or delete them only together, and do not turn or scale them.
- A level can have only one of the two Sumos, because the game finds their ring by its name.
- *On a round platform* brings a ring for the first two. Without it, the Sumo needs flat ground 24 m wide: who leaves this circle loses the round. The Mummy needs flat ground 22 m wide.
- The bosses come from your own disc. An exported mod has their settings and links, but no models, pictures or sounds of the game.
- An arch to a world of your own works in the game when both worlds are installed. Export them in one project. Vexx has the hearts and jars of the world that he is in, not those of the one he came from.
- A point that you pull keeps its seconds, so the platform becomes faster or slower there. Change *speed* to make it the same everywhere again.

## What to know

- **Copies of pickups:** the game remembers what was taken by *Saved in* and *Saved as number*. A copy has the same number until you change it.
- **Bosses** from the tab **Add** come alone, and only stand there. Use the tab **Action** for a fight.
- **What is in an exported mod:** of a level of the game, only your changes. Of a new world, all of it: your map, and the settings of the sky and lights from the level that you
  chose. Share only maps that are yours to share.
- Added hearts in a level of the game are saved with the game, and the doors of the hub count them.
- A project (`.vexxedit`) only has your changes. It fits the edition of the game that it was made with.
- **If the game stops with an error** after **Play from here**, the editor shows the error. All that the game wrote is in `play/game.txt`, in the folder of the editor.
- While there are changes that are not saved, a copy is written every 30 seconds. After a crash, the editor offers it.

## How it works

- `files/text_document` reads and writes `.atr` and `.ati` files without a loss. `vexxed-files <disc> check` proves it for all files of a disc.
- `editor/level_document` has the objects of a level, their IDs, and undo. `editor/project` saves the changes and writes the mod.
- `editor/stage` gives each object alone to the level reader of the game, so that it stands where it stands in the game.
- `editor/map_file` reads a map and writes its parts, `editor/solid_file` writes its collision with a search tree, and `editor/world` has the paint and puts the files
  of a world together. `editor/world_objects` has the start, sky, music and heart, and the checks. The settings of a world are a part `EDITOR_WORLD` in its document,
  which is only in the project and never in the mod.
- `editor/link_parts` makes and describes links, `editor/path_edit` the paths. `editor/zones`, `editor/puzzles` and `editor/arenas` make the objects of the tab **Action**.
  An arena is copied from the level where the boss lives: he, all that is linked to him in either direction, and what his type calls by a name. The repository only has the names of the levels
  and of those objects.
- A way from or to a custom world goes through the menus (`LeavesWorld` in `files/custom_worlds`, `Menus::WarpTo`), so that the saved values change with the world.
- `VEXXED_LOWEST` in the `.atr` of a world is the height of death. The original does not have it.
- `editor/session` is all that is open, `editor/view` the picture with the mouse, and `editor/window` and the files that end with `panel` or `panels` the rest of the window.
- The world of a level, for its name in the list, comes from its links: they write item 52 of `game.hst`, or, in the big levels outside, item 109 for the music.
