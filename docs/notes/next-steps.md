# The plan

Since 26 December 2026. The original's code is complete in Vexx Decompiled, so the port no longer looks for what is missing by playing. **The
[list of functions](../FUNCTIONS.md) decides what is built next**, one file of the original after another.

## The order

| Step | Area | Why here |
|---:|---|---|
| 1 | Collision | Vexx, creatures, particles and thrown things all need it. It is small |
| 2 | Vexx | The player notices his moves most. `PlayerObject.cpp` has the most open code of all files but `Actor.cpp` |
| 3 | Links | They start nearly everything that happens in a level |
| 4 | Levels, objects and machines | The largest area. It needs the collision and the links |
| 5 | Creatures | They need ways and walls that work for others than Vexx |
| 6 | Bosses | They are creatures with more rules. All are there, small things are open |
| 7 | Cameras | Can move forward if a step above needs one, such as the view through Vexx's eyes |
| 8 | Small games | |
| 9 | Particles and trails | They need the collision |
| 10 | Drawing | |
| 11 | Animation, sound, menus, movies | Little is open |
| 12 | Comparing with the original | From now on for each file where it can be done, and at the end for the rest |

The [dashboard](../dashboard.html) shows how much of each area is open.

## How a file is ported

1. Read the whole file in Vexx Decompiled, in its newest version, and its rows in [progress/functions](../progress/functions).
2. Write what is `partly` or `missing`, as clean and fast code of the port. The original's code is read, not copied.
3. Look at the values in the game's files too: what no object uses can be marked `unneeded`, with the reason.
4. Test it: with a test of its own, against the original's code where that can run, and in a level that uses it.
5. Change the marks and notes, then run `python3 tools/list_functions.py` and `python3 tools/generate_dashboard.py`.

A file is finished when none of its functions is `partly`, `missing` or `unchecked`. An area is finished when all its files are.

## What checks the result

- **Playing.** The [81 hearts](hearts.md) and a game from start to end show whether the parts work together. They do not choose the work.
- **The running original.** Times, brightness and colours come from the code and the files, and nobody has compared them with the game itself yet.
- **People with a real controller:** the vibration, and how hard the small games are.

After a large change, play the first level from start to end again, and one small game.

## What the files use

On 27 December 2026 the files of all 68 levels and the four small games were compared with what the port reads:

- **Links.** Every cause, condition, event and channel that they use is handled, or has no effect in the original either: "Mat", "Shadow", the lights
  of the kind "Static Light Ambient" (their function is empty on the GameCube), "jlvl" (the port always loads levels new). One thing is left out: the
  jewel `Sigil_7` in the igloo does not hop when the level begins.
- **Settings of objects.** The port reads all that the original uses, but for the distances at which things fade out (`a_ndd`, `a_mdd`, `p_nd`, `p_md`),
  which are left out on purpose. Some settings are not read by the original: `tad`, the speeds of the chandelier, `hva`, `vid`.

So what is still open is not in the files, but in how exactly the rules work: see the notes of the functions that are `partly` there.

## Outside of the list

These belong to the port, not to the original: a window to choose the disc image and taking the files out of it, a menu for the controls, and downloads
for the three systems. They are in the milestones of the dashboard.
