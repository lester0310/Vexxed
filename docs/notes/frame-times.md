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
| Animation | Bones and vertices of the characters |
| Drawing | The port's own drawing commands |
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
- More drawing calls cost more time. Fewer of them is the first thing to try: draw all copies of an object at once, and
  leave out what the camera does not see.
- Movement is 1 to 5% of the work so far. Enemies and other objects do not think or move by themselves yet, so this will grow.
- Three runs of `ac1` differed by less than 1% in the work. The waiting changes more, also with other programs that run.
  The computer was busy with other work during these measurements.
- The original game cannot be measured this way: its drawing code does not run in the port.
