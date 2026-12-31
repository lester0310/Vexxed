# Vexxed Level Editor

**Vexxed Level Editor** (`vexxed-editor`) changes the levels of your own copy of the game. It moves, adds and deletes enemies, pickups, platforms, triggers and
everything else that stands in a level, and makes new worlds from maps of your own. The result is a [mod](mods.md). Your disc or installed game is only read.

```bash
cmake --build --preset release --target vexxed-editor vexxed
./build/release/vexxed-editor orig/rom.rvz
```

Without a path, it offers the installed game. **Play from here** needs `vexxed` in the same folder.

`python3 tools/package_editor.py` makes an app with an icon and puts it into `build/packages`: a `.dmg` and a `.zip` for macOS, a `.zip` for Windows, an `.AppImage` and a
`.tar.gz` for Linux. The game is in it, too.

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
| Add many | **Row**, **Circle** or **Scatter** in the tab **Add**: choose a type, then pull in the picture. `Esc` ends it |
| Line up | Select several: *Side*, *Height* and *Depth* put them in line with the last one, *Space evenly* gives them the same distance |
| Groups | Select objects, give them a name at the right, and press *Save*. The group is then in the tab **Add**, in every level |
| Copy, delete | `Ctrl`/`Cmd`+`D`, `Delete` |
| Undo, redo | `Ctrl`/`Cmd`+`Z`, with `Shift` |
| Hide the lists | `L`, or the button **Lists**. The panel at the right is only there while something is selected |
| Save, play | `Ctrl`/`Cmd`+`S`, `Ctrl`/`Cmd`+`P` |

**View** has the grid, the steps for turning, *Sides of blocks come together*, and the marks for what cannot be seen in the game: triggers, cameras, paths, sounds. Marks behind something are faint.
What the game hides at the start, such as a heart that comes later, is half transparent.

The lists show a picture of each object. Objects with the same name get a number, in the order of the file, such as *Shard 12*.

Click on a point of a selected path to move only that point. An object on a path with fixed places takes its path along when it is moved.

## Blocks and models of your own

The first buttons of the tab **Add** make a box, a ramp, a round block or a ring. The scale of a block is its size in meters. *Model of your own...* takes a `.glb` file. Such objects
work in new worlds and in the levels of the game. Move, copy, turn and scale them, or give them a path like any platform. At the right are the colour, whether Vexx can stand on it, its
surface, and *White that is see-through*, for pictures from old maps that have a white background.

- A model can have up to 40,000 triangles. The project remembers where the file is, so keep it beside the project.
- All copies of a block share its look. Each click on a button makes a block with a look of its own.
- A ring is a zone: Vexx goes through it. **Against the clock** uses rings.

## Trying it

The arrow beside **Play from here** chooses what Vexx has then: jars, shards and hearts, so that you can try a door for five jars at once. He can also be safe from harm, or fly.

After the game is closed, the picture shows **the way that he went**: green on the ground, yellow in the air, and a mark where he died. *Forget his way* removes it.

**Look for traps**, in the tab **Check**, finds places that Vexx can reach but never leave, and pickups that he cannot reach. It marks them in red. It is an estimate: it knows his jumps,
climbable surfaces, updrafts and platforms on paths, but not every trick. Try what it finds.

## New worlds

**File > New world from a map (.glb)...**, or drop the file on the window. Blender writes such files with *Export > glTF 2.0*. The map gets a start, a sky, light and
music, and the tab **World** has the rest:

| Part | What it does |
|---|---|
| Name, picture | What players see on the page of the worlds |
| Map | Scale, turn and move it. *Show Vexx and his jumps* shows at the mouse how large he is, and how high and far he gets. *Read again* loads the file after you changed it |
| Start and goal | *Start here* puts Vexx in the middle of the picture. *Add the heart for six jars* also makes the link that shows it |
| Surfaces | *Paint with the mouse*: climbable, ledge, monkey bar, slippery, no wall jump, lava, not solid. `Shift` erases. *Find ledges* marks the ground above walls |
| Collision | The map itself is solid. If it has too many triangles for that, choose a simpler map that nobody sees |
| Sky, fog and music | Taken from any level of the game. *Own music* takes a `.wav` file, which repeats without end. *Vexx dies below* is the height where a fall ends |
| Time | *Begins at* is the hour of the day when he arrives. *A day takes* makes the days shorter, or lets the time stand still |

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
| On his way | A **checkpoint**, where Vexx comes back after a death, and a zone that shows a **message** |
| Waves of enemies | Select the enemies of each wave and press *The selected are the next wave*. A wave appears when the one before is defeated. At the end, something can open or appear |
| Against the clock | A race through rings, or shards and jars to collect in time. It starts in a zone and shows the seconds. If the time is over, everything begins again, but pickups that he has stay his |
| Bosses | The Sumo of Timberdale, the Mummy, or the Sumo of the Citadel, each with his ring, cameras, score and heart |

For a puzzle, select the enemies or pickups first and press *Use the selected* below **When**. Then select what should open or appear, and press the one below **Then**.

Enemies can have a path, too. They walk along it until they see Vexx. Plants stay where they are, and those that never walk ignore it.

What no tool covers can be made by hand: **What happens when**, at the right, lists the links of the selected object. Each says *when* something happens, and which objects then do *what*.

- As in the game, a button only goes down when Vexx jumps on it. To walk over it is not enough.
- **A boss is many objects.** *Select the Sumo of Timberdale* selects all of them. Move or delete them only together, and do not turn or scale them.
- A level can have only one of the two Sumos, because the game finds their ring by its name.
- *On a round platform* brings a ring for the first two. Without it, the Sumo needs flat ground 24 m wide: who leaves this circle loses the round. The Mummy needs flat ground 22 m wide.
- The bosses come from your own disc. An exported mod has their settings and links, but no models, pictures or sounds of the game.
- An arch to a world of your own works in the game when both worlds are installed. Export them in one project. Vexx has the hearts and jars of the world that he is in, not those of the one he came from.
- A point that you pull keeps its seconds, so the platform becomes faster or slower there. Change *speed* to make it the same everywhere again.

## Settings

The panel at the right shows the settings of the selected object with plain names. Rest the mouse on a name to see what it does and what the files of the game call it.

- What was a sum of numbers is a list with checkboxes now, such as *Stopped by*, *Hurts* or *Made of*. What the editor has no word for stays a number behind a plus: *Vexx + 1048576*. Do not change that part if
  you do not know it. *as a number* at the end of the list shows and takes the whole sum.
- Where only one of several things is possible, such as *How it pushes* or *Kind of damage*, there is a list to choose from.
- The links use the same words. *Waits before* are the seconds until an event happens.
- A setting that still has a short name in capital letters is not known to the editor. *Drawing flags* and *Flags of the scenery* have a name, but nobody knows yet what they do.

## What to know

- **Copies of pickups:** the game remembers what was taken by *Saved in* and *Saved as number*. A copy has the same number until you change it.
- **Bosses** from the tab **Add** come alone, and only stand there. Use the tab **Action** for a fight.
- **What is in an exported mod:** of a level of the game, only your changes. Of a new world, all of it: your map, and the settings of the sky and lights from the level that you
  chose. Share only maps that are yours to share.
- Added hearts in a level of the game are saved with the game, and the doors of the hub count them.
- **Export mod** asks for the name, who made it, and a short description. They are in `mod.txt`. If you change this file yourself, the editor leaves it alone.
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
- `editor/setting_info` has the names, explanations and choices for the settings and for the parameters of links.
- `editor/link_parts` makes and describes links, `editor/path_edit` the paths. `editor/zones`, `editor/puzzles` and `editor/arenas` make the objects of the tab **Action**.
  An arena is copied from the level where the boss lives: he, all that is linked to him in either direction, and what his type calls by a name. The repository only has the names of the levels
  and of those objects.
- `editor/own_models` has the blocks and models: a part `EDITOR_MODEL` for each in the document, and a type for each at the export. A solid model gets a type for each size in which it is used,
  because the game cannot scale what is solid. `editor/placing` has rows, circles, steps and groups.
- `editor/challenges` makes messages, checkpoints, waves and races out of links. A checkpoint is the event `vexxed_checkpoint`, which the original does not have.
- `editor/reach` finds the traps: it divides the ground into small squares and follows walks, jumps, climbs and platforms between them. A place counts if there is a way there, but none back.
- `--trail FILE` lets the game write where Vexx goes, and `editor/walked` reads it. `--value`, `--god` and `--fly` set up a test.
- A way from or to a custom world goes through the menus (`LeavesWorld` in `files/custom_worlds`, `Menus::WarpTo`), so that the saved values change with the world.
- `VEXXED_LOWEST` in the `.atr` of a world is the height of death, `VEXXED_HOUR`, `VEXXED_DAY` and `VEXXED_MUSIC` are its time and its own music, and `picture.png` beside it is the one for
  the menu. The original does not have them.
- `editor/session` is all that is open, `editor/view` the picture with the mouse, and `editor/window` and the files that end with `panel` or `panels` the rest of the window.
- The world of a level, for its name in the list, comes from its links: they write item 52 of `game.hst`, or, in the big levels outside, item 109 for the music.
