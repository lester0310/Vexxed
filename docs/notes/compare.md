# Comparing with the original game

Two things compare the port with the original:

- `vexxed-compare` runs a part of the original's code on this computer, beside the port's. It has only the hit test, because the rest
  of the game's code does not run outside the console. See `tools/compare_speed.py`.
- **Traces**, described here: the original game runs in Dolphin, the port runs beside it with the same input, and both write down
  what Vexx does in each frame. This covers every rule of the game that shows in his place, speed, angles, health or mode.

**State (31 December 2026): it works.** 26 scenes are recorded from the original in `tests/scenes`. 24 are the same in the port, and 2
differ for a reason that is written down (see [Scenes](#scenes)).

```bash
python3 tools/compare_scene.py orig/rom.rvz
```

plays all scenes in the port (about 5 seconds, no window, no Dolphin) and fails if one is not as expected.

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

What still differs:

- `ledge_tower`: near the end of a pull-up onto uneven rock his body touches it, and the original throws him off. The port looks only over
  his head: with the original's rule he would fall from good ledges, too, because the port does not move him sideways with the animation.
- `slash_against_a_slope`: at a slope in the temple the original brings him back down in a slash, the port lets him go up. Not explained yet.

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
