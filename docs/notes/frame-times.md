# What each part of a frame costs

25 December 2026, on an Apple M6 with macOS, release build, window of 1024 x 768 points.

Press F in a level, or start with `--times`, to see the times while you play. To compare two versions of the port, use
the benchmark. Vexx always runs the same way, without the limit of the screen, and 600 frames are measured:

```bash
./build/release/vexxed orig/rom.rvz --level data/levels/world1/split/ac1/ac1.atr --benchmark
```

| Part | What it is |
|---|---|
| Movement | Vexx and the camera, with everything they bump into |
| Animation | Bones, faces and vertices of the characters |
| Effects | Particles and trails: moving and drawing them |
| Drawing | The other drawing commands of the port |
| Aurora | Aurora turns them into commands for the graphics card. This includes waiting for Aurora's own threads |
| Waiting | For the graphics card and the screen. It is not the exact time of the graphics card |
| All work | The frame without the waiting |

"Slow" is a slow moment: only one of 100 frames takes longer.

## The first results

Averages in milliseconds. At 60 frames a second, a frame may take 16.7 ms.

| Level | Drawing calls | Movement | Animation | Drawing | Aurora | All work |
|---|---|---|---|---|---|---|
| `world1/.../ac1` | 771 | 0.02 | 0.03 | 0.25 | 1.76 | 2.11 |
| `world4/.../sumo_midboss` | 412 | 0.02 | 0.03 | 0.11 | 1.04 | 1.23 |
| `world5/.../escher_5` | 228 | 0.01 | 0.01 | 0.20 | 0.84 | 1.10 |
| `world2/.../hiddencity` | 186 | 0.01 | 0.02 | 0.10 | 0.72 | 0.88 |
| `world4/.../gate_cinema` | 137 | 0.02 | 0.01 | 0.04 | 0.32 | 0.41 |

- **Drawing is what costs time**: Aurora's part and the port's drawing commands are about 90% of the work.
- More drawing calls cost more time, so there should be fewer of them: see below.
- Movement is 1 to 5% of the work so far. Enemies and other objects do not think or move by themselves yet, so this will grow.
- Three runs of `ac1` differed by less than 1% in the work. The waiting changes more, also with other programs that run.
  The computer was busy with other work during these measurements.
- The original game cannot be measured this way: its drawing code does not run in the port.

## Fewer drawing calls

Also 25 December 2026. Two changes in `src/video/model.cpp`:

- **What the camera cannot see is not drawn.** Every piece of a model has a box around it. A piece is left out only if
  its box is completely outside one side of the picture (`src/video/view_area.cpp`). Characters have a box around their
  current pose.
- **Copies of an object are drawn together**, up to 10 with one call. The graphics chip can hold 10 places at once, and
  every vertex says which one it uses.

The old and the new version ran in turns, three times each. These are the middle results, for all work in one frame:

| Level | Calls before | Calls now | Work before | Work now |
|---|---|---|---|---|
| `world1/.../ac1` | 771 | 67 | 1.60 ms | 0.49 ms |
| `world4/.../sumo_midboss` | 412 | 25 | 0.87 ms | 0.17 ms |
| `world5/.../escher_5` | 228 | 68 | 0.92 ms | 0.47 ms |
| `world2/.../hiddencity` | 186 | 8 | 0.69 ms | 0.19 ms |
| `world4/.../gate_cinema` | 137 | 11 | 0.29 ms | 0.12 ms |

- Almost all of the time comes from the first change. Joining the copies took `ac1` from 167 to 67 calls, but saved only
  about 5% more time there.
- The waiting for the graphics card and the screen did not get shorter.
- **Pictures**: 28 screenshots of 10 levels, before and after. 21 are identical, the others differ in 4 to 135 of
  3.1 million pixels, on thin edges. In two levels, the old version also differs from itself. In `sumo_midboss`, one of the
  pieces that change these pixels is completely behind the camera, so it was right to leave it out.
- The first frame still draws everything, because Aurora prepares a material when it is drawn for the first time.
- **The benchmark shows more gain than playing does.** On its fixed way, Vexx often faces a wall, and then little is
  visible. With an open view of a level, there were 200 calls and 1.86 ms of work, still at the 120 frames a second of the
  screen.

## Less work for Aurora

28 December 2026. Two changes, found by sampling the game in `ac1` (`sample` on macOS):

- **Each texture is told to Aurora once** (`src/video/picture.cpp`). The port made a new texture object every time a
  material used a texture. Aurora did not know it then, and read all of the pixels again to find out whether it had seen
  them before. This was the largest part of its work.
- **Character vertices are packed** (`src/video/character.cpp`). Only places and directions are sent to the graphics
  chip, not the bones and weights beside them: 24 bytes for each vertex instead of about 88.

Three runs of the benchmark each, average and slow moment of all work in one frame:

| Level | Work before | Work now | Slow before | Slow now |
|---|---|---|---|---|
| `world1/.../ac1` | 1.6 to 2.0 ms | 0.73 ms | 3.4 ms | 1.2 ms |
| `world2/.../dragonsreach` | 0.9 to 1.4 ms | 0.31 to 0.38 ms | 1.4 to 1.6 ms | 0.7 to 0.8 ms |

`gate_beta`, measured with the first change only, went from about 0.48 ms to 0.16 ms.

Screenshots of 4 levels, the night sky, the main menu and a movie, before and after, are the same, except for a few
pixels that also differ between two runs of the old version.
