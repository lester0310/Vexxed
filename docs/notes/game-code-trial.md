# Trial: the game's own code in a 64-bit program

25 December 2026, with Vexx Decompiled at `9134a048` and later. That folder was only read.

**Result: it works.** The game's own hit test for collisions runs on a Mac with Apple Silicon. In 1,305,000 random
movements against the 1,305 collision models of the disc, it gives the same answer as `src/collision/solid_world.cpp`:
the same hits, distances, points and directions.

The trial used seven files: `collision`, `collision_octree_leaf`, `collision_octree_might_touch`,
`collision_octree_query`, `collision_octree_records`, `collision_octree_sphere_collision` and `intersection`.
Its own code only loaded the models, called the game's functions, and stood in for the square roots.
The trial program is not in this repository.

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

`python3 tools/check_game_code.py` counts what compiles for this computer:

- **1,701 of 2,461 files (69%)** compile without a change. `TARGET_GC` must not be defined: it switches on checks that
  only fit the GameCube.
- **About 2,145 (87%)** compile after one change that a script can make: `operator new` with the size type of the
  computer, in 46 files.
- About 130 of the others contain assembly, mostly GameCube system code that Aurora replaces.

Compiling is not enough. A rough text search finds fixed gaps or raw offsets in about 600 files, and 627 type names
that are defined in more than one file (`CActor` in 67). Each can hide a mistake like that of `CCollision`.
Besides that, about 2,500 names of data are used that exist only in the retail file.

## Decision

**Vexx Decompiled is a submodule**, `extern/vexx-decompiled`, and the fixes are made there:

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

Next, bring the game in part by part, each tested against the port's version like here. Two rules follow from the trial:

- Build the game code with Clang on all three systems. 174 files use `__asm__("name")`, which Microsoft's compiler does not know.
- On macOS those names lack the underscore that other names get, so the build must join them.
