# Comparing with the original game

Two things compare the port with the original:

- `vexxed-compare` runs a part of the original's code on this computer, beside the port's. It has only the hit test, because the rest
  of the game's code does not run outside the console. See `tools/compare_speed.py`.
- **Traces**, described here: the original game runs in Dolphin, the port runs beside it with the same input, and both write down
  what Vexx does in each frame. This covers every rule of the game that shows in his place, speed, angles, health or mode.

**State (31 December 2026): it works.** 29 scenes are recorded from the original in `tests/scenes`, and all are the same in the port
(see [Scenes](#scenes)).

```bash
python3 tools/compare_scene.py orig/rom.rvz
```

plays all scenes in the port (about 6 seconds, no window, no Dolphin) and fails if one is not as expected.

## The parts

| Part | What it does |
|---|---|
| `vexxed --trace FILE` | The port writes the trace (`src/app/state_trace.hpp`). The time of a frame is then always 1/60 s, so two runs give the same file. |
| `tools/record_original.py` | Writes the same trace from the original in Dolphin, and gives it the buttons of the input script. |
| `tools/compare_traces.py` | Compares two traces and reports where they part. Exit code 1 if they do. |
| `tools/compare_scene.py` | Plays a recorded scene in the port, from the place where the original began, and compares. |

A trace is a text file: `l NAME` for the level, then a line for each frame with `time x y z vx vy vz yaw lean view health ground
mode`, with tabs between them. `view` is where the stick points when it is pushed forward, so the angle of the camera. `mode` is the name of the game's own table of modes (`m_ModeTable` of `CPlayerObject`), which the port also
uses for links (`ModeName`).

The original measures the time of each frame. The recorder sets it to 1/60 s, the step of the port, so both compute with the same
steps. In a run and a jump over level ground the two then agree to 0.1 mm and 0.0001 m/s, frame by frame.

**The camera of the original steers both.** The cameras part a little, and then "forward" would be another direction. So
`tools/compare_scene.py` gives the port the angles of the original for the stick (`--steer`), and only what Vexx does is compared. How far
the port's own camera is away is reported, but does not count.

**What counts as a difference:** a value that is too far away for longer than 0.06 s (`--late`), because a mode may begin a frame
earlier or later. The place may also differ by the way of one frame, which is 0.67 m in the fastest fall.

**The stick:** the original divides what it reads by 85, takes nothing below 0.2, and full from 0.9 (`GC_Input.cpp`). The recorder
sends the inverse, so a stick that is pushed halfway arrives as such.

## Scenes

A scene is short, a few seconds, and checks one thing. Long scenes part for reasons that are no mistakes, such as random numbers. Its
folder in `tests/scenes` holds:

| File | What |
|---|---|
| `level.txt`, `input.txt` | the level and the input script |
| `start.txt` | optional: x y z degrees of his feet; without it, the start of the level |
| `settle.txt` | optional: seconds that he stands there first (2); 0 for a scene that begins in the air |
| `limits.txt` | optional: options for `tools/compare_traces.py`, such as `--place 0.1` |
| `known.txt` | optional: why the port differs. Then a difference is no failure, but the scene becoming the same is one, so that the file goes away with the mistake |
| `original.tsv` | the trace of the original, written by the recorder |

In both games he stands at the start from the first frame of the level, "camera behind him" is pressed after 0.1 s, and the script
begins when he has settled.

To record (Dolphin 2612 in /Applications, about 5 seconds for each scene):

```bash
python3 tools/record_original.py orig/rom.rvz tests/scenes/pole tests/scenes/bar
```

No saved state and no hand is needed. Dolphin runs hidden, without picture and sound, but it takes the front for a moment when it
starts. Several can run beside each other with different `--port`. Its settings are in `build/dolphin-PORT`, not in the user's folder.

What the scenes have shown, fixed on 31 December 2026 (`TestAsInOriginal` in `tests/movement_test.cpp` and `tests/water_test.cpp` check it without a disc):

- An animation that plays once ends one of its pictures (1/30 s) before the last (`CSkeletonStream::UpdateTime`, `Vexx::ClipEnd`).
- He lands with the speed along the ground that he had, also against the edge of a step.
- A pressed jump waits 0.3 s for the landing. `jinx.atr` has other values for this and for some more, which the released game does not read.
- A skid gets slower from its first step, and keeps its direction.
- From standing he runs 0.15 s after the stick is pushed, if he has to turn far. The rest of a turn is one value for all modes
  (`m_yawStep`, `Vexx::m_turnLeft`): he finishes it when the stick is let go, also after a landing and at the surface of the water.
- The ground blast holds him for 0.5 s, in which he sinks a little. After an uppercut nothing is left of its speed.
- Poles and monkey bars: he climbs on at once, in the rhythm of his hands, and his hands do not drift to the side.
- Water: strokes begin a step later, jumps out of it are lower, and the leap to the shore keeps his speed.
- The fastest fall is 40 m/s, not 40.5. In a fall out of the level he flies on to the side.
- After a death the picture gets black for 2 s before the level begins again.

What the last two scenes that differed have shown, fixed on the same day (`TestAsInOriginal` and `TestLedges` in
`tests/movement_test.cpp`, `TestOwnSpeedOfVexx` in `tests/level_links_test.cpp`):

- **The level itself stops his claws** (`slash_against_a_slope`). A slash looks for an obstacle between him and its blow, among objects of
  the kinds 1, 2 and 256 without health. The original gives the level the kind 2; the port gave it none, so only objects threw him back
  (`LevelReactions::StopsBlow`). The scene hit a low mound, not a wall.
- **A link then brings his speed forward to 0 in 0.2 s**, slowly at first. It reads the speed along his own axes
  (`CMachinePartFormula::ChannelValue`), which the port answered with 0, so the change began at 0 and did nothing. In a slash this speed
  is only what is left of his run (`Vexx::LinkSpeed`): the animation moves him on top of it and is no part of it.
- **A pull-up follows its animation all the way** (`ledge_tower`, `ledge_pull_up`): he leans back 8 cm, and ends 24 cm in front of where
  his hands were. The port only lifted him, so he stood at the very edge. What he holds on to does not stop him on the way
  (`ShouldCollideWith`), everything else does: in the first 0.2 s he slides along it, after that it throws him back from the ledge. At the
  tower his head pushes him 3 cm aside from the next rock at once, and his feet touch it 0.6 s later.
- **An animation that carries him begins slowly**, because the original blends from the pose that he had and moves him by what the
  blended body does. How slowly is in his file (`trns` and `deft`: 0.2 s, slow at both ends). The pull-up and the leap to the shore do
  this now (`Vexx::CarriedPart`); the leap was 0.49 m away from the original before, and is 0.09 m now.

What still differs, inside the limits:

- The slashes do not begin slowly yet: their first frames are up to 0.1 m away. The pose before them is not at the same place as their
  first picture, which the rule above does not cover.
- At the mound the original's speed slides a little to the side along it (0.1 m in the scene).
- When he catches a ledge, the original swings him in for a moment (0.25 m).
- That the level stops his claws is checked only by the scene, so only with the disc.

## How the recorder reads the game

It speaks the remote protocol of GDB with Dolphin, and stops the game at two places in each frame:

- `Update__13CPlayerObjectFf`: the first register points to the player. From there: the place at +72 (0.62 above his feet), the rotation
  at +244, and the pointers to the physics (+276, speed at +28), the mode (+324) and the health (+512, value at +4); whether he stands
  at +2124. The game stops before the update, so what a frame did shows at the next stop.
- `PADRead`: its code is replaced by a few instructions that store three registers as the state of the controller, and the recorder
  sets these registers. A write to the memory costs Dolphin 50 ms, because it drops the code that it has compiled; a write to a
  register costs nothing.

To begin, it taps through the front end to the main menu. Leaving earlier fails: the archives with Vexx are not open, or the movie of
the intro still holds the memory that large levels need. Then it calls the game's own `RestartLevel` with the file of the level.

## Limits

- Only Vexx is recorded. Creatures and bosses need their own values; the same way works for them (`Update` of their class).
- `original.tsv` repeats exactly, except where something random takes part (a creature, the movement of water: 2 cm).
- The speed of the original is 0 while an animation moves him, so speed is reported but does not count (`--speed` makes it count).
- The first level (`ac1`) locks the controls with its opening scene, so no scene can use it yet.
- It cannot run on GitHub, where there is no disc.

## Own levels in the original (tried on 31 December 2026)

The original can load a level that is not on the disc, so a test level can run in both games.

- `CJinxedGame::InitializeFileSystem` mounts `patch0.tre`, `patch1.tre` and so on beside `supertree0.tre`, if they are there. A later
  archive is searched first (`CTreeFileManager::MountTreeInternal`), so a patch can also replace a file of the game.
- Dolphin starts from a folder: `dolphin-tool extract` writes `sys` and `files`, and `files/patch0.tre` is seen by the game. The form
  of an archive is in `files/tree_archive.hpp`.
- A level `x.atr` needs, by its own name, `data\precachelists\autolists\x.pcl` (the list of what to load) and
  `data\precachelists\autolists\x0.tre`, an archive inside the archive with the files of the level: its geometry and its types. Without
  the second one the game halts in `Iff::open`. That inner archive is searched before all others.
- `RestartLevel` with the new name then loads it (`tools/record_original.py` calls it).

First use: the shards of a copy of the Podling garden got another flag on their ball. With the flag 1 Vexx still takes them from the
same distance; with the flag 2 he does not touch them at all. That is the rule of `LinkedLevel::ShapeFlags`. A ball of 3 m at the scale
0.6 was touched when the nearest ball of his body was 2.12 m away: radius times scale plus 0.3.

## The test level (`tools/physics_level.py`)

One level of our own that has every kind of ground and object that a comparison needs, so that nobody has to look for a place in the
game. Both games load the same files.

    python3 tools/physics_level.py orig/rom.rvz build      the mod for the port and the disc folder for Dolphin, in build/physics
    python3 tools/physics_level.py orig/rom.rvz record     records the scenes of tests/physics in the original
    python3 tools/physics_level.py orig/rom.rvz compare    plays them in the port and compares

- `vexxed-physics-level` (`src/tools/physics_level_main.cpp`) writes the level as a world of the editor: `data\levels\custom\physics\physics.atr`.
  The ground is made in the code; the objects are the lines of `tests/physics/objects.txt`.
- For the original, the tool extracts the disc once with `dolphin-tool`, and writes `patch0.tre` with the level, its list and its inner
  archive. List and inner archive are those of a level of the game, the donor (`DONOR`, the Podling garden), plus the files of our level.
  So the objects can only have types that the donor has: its creatures, platforms, pickups and crates. The tool names those that are missing.
- The ground of the original needs a picture: without a `MESH` part the game never gives the level its collision
  (`CGeometry::LoadFinished` calls `HandleMeshLoaded` only then). The tool borrows the picture of the smallest model of the donor.
- Two faults of the editor's ground file came out on the way, and are fixed: its parts were not linked to their first child and to
  the next one beside them, which `Iff::seekForm` of the original follows, and the box `Boun` was missing in the collision.
- A scene is a folder as in `tests/scenes`, with `level.txt`, `start.txt` and `input.txt`. Turned by -90 degrees he runs towards +x.

The lanes go towards +x from x = 0, are 10 m wide, and Vexx starts at -10, 0, 0:

| z | What is there |
|---|---|
| 0 | Flat ground. Behind the start, platforms 6 m (x -50 to -40) and 15 m high (x -80 to -70) to fall from |
| 20, 40, 60, 80 | Slopes of 15, 30, 40 and 50 degrees, 10 m long, each with a platform of 8 m at its top |
| -20 | Steps of 0.2 m, 0.36 m, 0.5 m and 1 m, then a wall of 12 m |
| -40 | Two walls of 14 m, 4 m apart (x 2 and x 6) |
| -60 | Ledges 1.6 m, 2.2 m and 3 m high |
| -80 | Platforms 2 m high with gaps of 4 m and 7 m |
| 100 | Objects: a health pickup (x 5), shards (x 12), a crate (x 20), a pole (x -20) |
| -100 | A Puggle (x 30) |

What the first thirteen scenes found:

- **Fixed:** over an edge the port stopped in the air for one step and began its fall with no speed. The original falls on with the speed
  that his feet already have (-3.5 m/s at a run). He was 0.3 m too high after 0.1 s and landed 0.1 s late.
- **Known, not fixed** (`known.txt` of the scene): a step of 0.2 m slows the original for a moment; against a slope of 50 degrees the
  original stops 7 cm before it and does not bounce back; at the end of a skid on an edge the original slips off at once; a small drift
  after a jump that falls short.

### Objects in a scene

A scene with a `watch.txt` also follows objects: the names in it are those of `tests/physics/objects.txt`. Both games then write a
second file with the place of each of them in every frame, or `-` for one that is gone (taken, destroyed, hidden):
`original_objects.tsv` from `record`, and the port with `--trace-objects FILE --watch NAME,NAME`. The original finds an object by
its name in every frame (`CActorTree::FirstActorByName`), so one that was removed is not read from freed memory.

`compare` says for each object how far it moves and how far apart the two games are, and when it is gone in each (0.5 s apart is
allowed). `objects_limit.txt` of a scene sets what is allowed, 0.25 m without it:

- `0.4`: this many meters.
- `0.05 y`: only the height counts. For what the game throws in a random direction, such as a health.
- `1 path`: the way that it has gone since the scene began counts, not where it is. For what walks in a random direction.

`settle.txt` with 0 begins the scene with the level, so that a creature is still where the level put it.

What the scenes with objects found:

- **Fixed: a health that stands in the level.** Its own links throw it up 0.1 s after the start (10 m/s, and up to 3 m/s to a random
  side, which fades), turn its collision on after 0.5 s, and set 6 m/s up at each bounce. The port gave a speed only to pickups
  that appear, so this one fell through the ground. Now the height is the same within 1 cm for 5 s, and Vexx takes it at the same
  time (2.27 s and 2.32 s).
- **Fixed: a bounce uses the rest of the step.** The port's pickup rested on the ground for a frame at each bounce.
- **Fixed: a blow that pushes away from Vexx pushes in space**, along the line from his middle to the creature, not along the
  ground. So the third slash lifts a Puggle with 4.9 m/s and not with 6. A blow that pushes "where he looks, but never towards him"
  turns round for a creature behind him; the port pushed it away from him instead.
- **The same:** a Puggle walks with 0.48 m/s, stands 1 s when it has seen him, and comes in hops of the same speeds; three slashes
  kill it at the same time (2.02 s and 2.00 s).
- **Random in both games,** so not compared: where a Puggle walks, and how long it waits first.
- **Known, not fixed:** a creature of the original begins to fall 0.2 s after the level starts, in the port at once; a blow moves
  a creature one frame later in the port; the crate of the Podling garden has no ball as its shape and falls through the ground in
  the original, while it rests in the port (`known.txt` of `crate_pushed`; this is the open point of section 6 of the audit).

Not done yet: moving platforms, and a loose object that both games let rest (a donor with a barrel or a ball).

## Tricks of the original (tried on 31 December 2026)

A video of ways out of the levels of the original was tried in both games, each spot as a scene that places Vexx with `start.txt`.

- **The same now: the doors of the Summit of the Sages.** A high jump in the doorway lets the doors close on Vexx. In the original a
  thing that nothing can move, and that turns, first shoves who is in its way (the level can stop that), and then puts him where
  the rest of its turn leads, without a look at the level (`CActor::Turn`). So the leaf takes him through the wall of the corridor,
  and he falls out of the level. The port had only the shove. It has both now (`TurnAlong`), and falls out in the same try, a jump
  from z 106.01. At 105.91 and 106.22 the port still opens the doors once more where the original does not.
- **The same: the palms of the Podling garden.** Vexx slides off three palms to the same places in both games.
- **The same: the pillar of the Waterhead.** It holds from outside, lets him out from inside, and its top is solid. The way in of
  the video needs the raised water and the moving tube, most likely by the same rule as the doors. Not tried.
- **The same within 0.3 m: the wall of leaves in the Podling garden.** Both stand on it, and both find the water behind it.
- **Different on purpose: a fall out of a level.** The original lets Vexx fall for ever (30 s recorded). The port starts him again
  when he is 20 m below the level.

The recorder goes on when the player is gone for a moment (a change of level frees him): it writes the line before once more.
All 28 stored scenes were recorded again that day: 26 the same byte for byte, 2 within the limits (both in water).

