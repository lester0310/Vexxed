# Trial: the game's own code in a 64-bit program

25 December 2026, with Vexx Decompiled at `9134a048` and later. That folder was only read.

**Result: it works.** The game's own hit test for collisions runs on a Mac with Apple Silicon. In 1,305,000 random
movements against the 1,305 collision models of the disc, it gives the same answer as `src/collision/solid_world.cpp`:
the same hits, distances, points and directions.

The trial used seven files: `collision`, `collision_octree_leaf`, `collision_octree_might_touch`,
`collision_octree_query`, `collision_octree_records`, `collision_octree_sphere_collision` and `intersection`.
Its own code only loaded the models, called the game's functions, and stood in for the square roots.
The trial program is not in this repository.

**Since 26 December 2026** the comparison uses the finished source, where each original file is one file again: `Collision.cpp`, `CollisionOctree.cpp`
and `Intersection.cpp`. In 250,000 movements the results are still the same. The files also load models with classes that are not here; the linker
leaves that out. The names of files below are those of the trial.

## What had to change

| Problem | Where | How it shows |
|---|---|---|
| A pointer is compared as a 32-bit number | `collision_octree_query` | Does not compile |
| Two files describe `CCollision` differently: a pointer and more, or five numbers | `collision_octree_face.hpp` | **Compiles, but wrong**: with only the compile errors fixed, about half of the hits had a wrong distance |
| A flag is read as "the second byte", which is another byte on PC processors | `collision_octree_face.hpp` | **Compiles, but wrong** when some faces are switched off (not tested) |
| Function names: C++ functions get other names from a modern compiler than the names that other files ask for | 3 names here | Does not link |
| Numbers such as 4, 28 and 68 for the size of things that hold pointers | the loaders (`collision_octree_load_*`), not used here | **Compiles, but wrong** |

## What it found

- **A mistake in the port, now fixed.** The game forgets that a corner needs a test when it goes on to the next edge.
  The port remembered it, and so reported a few hits that the game does not have (about 1 in 400).
- **A bug in the original.** `MovingSphereCollidesWithLine` does not set `nearSegment` when the ball moves, but the
  caller reads it. Retail does the same, so it uses what was left in memory. A port must set it: without that, the
  results change from run to run. The trial and the port use "yes"; what the GameCube mostly finds there is not known.

## The rest of the code

`python3 tools/check_game_code.py` counts what compiles for this computer. With the finished source it is 198 of 584 files (34%). That is fewer than in
the trial because the files are whole now, and one place that does not fit stops a large file; 244 of them only need `operator new` with the size type of
the computer. The figures of the trial:

- **1,701 of 2,461 files (69%)** compile without a change. `TARGET_GC` must not be defined: it switches on checks that
  only fit the GameCube.
- **About 2,145 (87%)** compile after one change that a script can make: `operator new` with the size type of the
  computer, in 46 files.
- About 130 of the others contain assembly, mostly GameCube system code that Aurora replaces.

Compiling is not enough. A rough text search finds fixed gaps or raw offsets in about 600 files, and 627 type names
that are defined in more than one file (`CActor` in 67). Each can hide a mistake like that of `CCollision`.
Besides that, about 2,500 names of data are used that exist only in the retail file.

## Decision

The two projects have different goals:

- **Vexx Decompiled** stays the original, byte for byte.
- **Vexxed** gets its own code: clean, fast and for modern computers. Players never run the original code.

So the original is what the port is compared with. Each part is written after the original, then both run with the same
input, and the results must be the same. The first part is the hit test. Its first version was slower than the
original. Now it is 13% faster (459 and 517 ns for one movement on an Apple M6), with the same results. One way
to make it faster still was left out: it changed which of several walls counts when they are touched at the same moment.

The model for this is what Kaze Emanuar did with Super Mario 64: read and understand all of the code, then make it clean
and fast, and measure every step ([video](https://www.youtube.com/watch?v=t_rzYnXEQlE)). That work is for the Nintendo 64
itself, and the port is for modern computers, so not everything carries over:

| Useful here too | Only for the old console |
|---|---|
| Draw all copies of a thing at once | Which part of the memory holds what |
| Calculate a thing once, not once for each object | Smaller code instead of faster code |
| Keep data together that is used together | Instructions written for that processor |
| Remove code that is doubled, unused or only for debugging | Removing safety checks: they cost almost nothing here |

`python3 tools/compare_speed.py <disc image>` compares the results and the speed of both versions. With `--save` it adds
them to the Performance tab of the dashboard. Both are compiled for the same computer with the same optimization, so the
figures do not say how fast something would be on a GameCube.

**Vexx Decompiled is a submodule**, `extern/vexx-decompiled`, and fixes that the comparisons need are made there:

- Most fixes do not change the GameCube program. The two descriptions of `CCollision` take the same space there, so its byte check
  still protects the work. That is also why one shared definition for each class helps the port most.
- Code for one side only goes between `#ifdef TARGET_GC`, as some files do already.
- A copy would go stale, because Vexx Decompiled still changes every day.

To take a newer version, push Vexx Decompiled first. Then, in this repository:

```bash
git submodule update --remote extern/vexx-decompiled
python3 tools/check_game_code.py
git commit -m "Update Vexx Decompiled" extern/vexx-decompiled
```

Do not edit the files in the submodule. Change them in your own folder of Vexx Decompiled.

Two rules for running the original code follow from the trial:

- Build it with Clang on all three systems. 174 files use `__asm__("name")`, which Microsoft's compiler does not know.
- On macOS those names lack the underscore that other names get, so the build must join them.

## Running the original hit test

The build option `VEXXED_GAME_CODE` puts the original hit test into Vexxed, to compare both while playing. It is off
by default. To build and start it:

```bash
cmake --preset release -B build/game-code -DVEXXED_GAME_CODE=ON
cmake --build build/game-code
build/game-code/vexxed orig/rom.rvz --level data/levels/world1/split/ac1/ac1.atr --play
```

It needs Clang; on Windows that is `clang-cl`. With `-DVEXXED_DECOMP_DIR=<folder>` it takes the code from another folder of
Vexx Decompiled. With `--play`, the first line in the terminal says which hit test runs.

Then everything that asks the level for a hit, such as Vexx and the camera, uses the game's code. `src/game_code/` holds
the connection: `hit_test.cpp` turns the port's mesh into the game's structures, and `stand_ins.cpp` has what the code
asks for and what is not there yet. A function that nothing may call yet stops the program with a message.

What had to be fixed in Vexx Decompiled (the GameCube program stays the same, byte for byte):

- `collision_octree_face.hpp` uses the shared `CCollision` instead of its own description.
- The parts of a face's flags have their place for both byte orders.
- Pointers are compared with `game_ptrdiff_t`, and the list of materials allows for 8-byte pointers.
- `MovingSphereCollidesWithLine` sets `nearSegment` in a port.
- `game_allocator.hpp` no longer needs C++11 in a port. That alone lets 45 more files compile.

Still open: the game's own loaders of these models (`collision_octree_load_*`) have fixed sizes, so the port's reader is
used. The kinds of faces that do not collide are one variable with two names in the game's source, and here they are two.
The option was played only on a Mac. GitHub builds it and runs its tests on Windows, Linux and macOS.
