# Every function of the original game

This list tracks implementation, function by function. [Porting progress](PORTING-PROGRESS.md) describes what players can try.
The [release checklist](notes/next-steps.md) covers package checks, playtesting and comparisons with the original.

The functions come from the finished decompilation, Vexx Decompiled `690cd911` of 2026-12-26. The lists are text files, one for each area:
[docs/progress/functions](progress/functions). They have 10,715 functions, one fewer than Vexx Decompiled counts: that one has no name of its own.

| Mark | Meaning |
|---|---|
| `ported` | The port has code that does the same job. The note says where |
| `partly` | The port has it, but what the note names is missing or different |
| `missing` | The port does not do this |
| `unchecked` | Nobody has compared it with the port yet, or it could not be decided |
| `replaced` | Something else does its job: standard C++, Aurora, SDL, or the port's own way to load and draw |
| `unneeded` | For debugging, never used, or only for the console. The note says why |
| `generated` | Made by the compiler: lists, destructors, start-up code |
| `small` | Up to 8 instructions, usually to give or keep one value. It belongs to the thing that it is a part of |

**`ported` does not mean "the same as the original".** The port is written anew, so a function can be there and still behave differently.
The marks of 2026-12-26 come from reading both sources, and for small functions often only from the name and what surrounds it. Eight of the `ported` ones were
read a second time, and all were right. That is a small sample, so expect some wrong marks. Only the hit test was run against the original code
([compare_speed.py](../tools/compare_speed.py)).

**A file is finished** when none of its functions is `partly`, `missing` or `unchecked`.

## How to keep this up to date

1. When a function is ported, change its mark and note in [docs/progress/functions](progress/functions).
2. Run `python3 tools/list_functions.py`, then `python3 tools/generate_dashboard.py`.
3. After a change in Vexx Decompiled, run `python3 tools/list_functions.py --decomp <folder>`. It reads names, files and sizes again, and keeps the marks.
4. When an area has nothing open, set its task in [tasks.toml](progress/tasks.toml) to `done`. The dashboard refuses that earlier.

## Overview

<!-- functions:start -->
The [dashboard](dashboard.html) tracks **5,179** functions outside Libraries and memory. **4,021** are ported and **1,158** are replaced. The **other** column groups unneeded, compiler-generated and small functions.

| Area | ported | replaced | partly | missing | not checked | other |
|---|---:|---:|---:|---:|---:|---:|
| [Libraries and memory](progress/functions/libraries.tsv) |  | 2017 |  |  |  | 698 |
| [Vexx](progress/functions/vexx.tsv) | 584 | 37 |  |  |  | 110 |
| [Cameras](progress/functions/cameras.tsv) | 189 | 42 |  |  |  | 106 |
| [Bosses](progress/functions/bosses.tsv) | 389 | 6 |  |  |  | 341 |
| [Creatures](progress/functions/creatures.tsv) | 491 | 98 |  |  |  | 473 |
| [Small games](progress/functions/small-games.tsv) | 101 | 1 |  |  |  | 60 |
| [Links: what reacts to what](progress/functions/links.tsv) | 510 | 21 |  |  |  | 163 |
| [Collision](progress/functions/collision.tsv) | 66 | 61 |  |  |  | 46 |
| [Animation and faces](progress/functions/animation.tsv) | 46 | 25 |  |  |  | 42 |
| [Particles and trails](progress/functions/particles.tsv) | 450 | 69 |  |  |  | 234 |
| [Sound](progress/functions/sound.tsv) | 78 | 35 |  |  |  | 112 |
| [Menus, display and saving](progress/functions/menus.tsv) | 134 | 149 |  |  |  | 199 |
| [Movies](progress/functions/movies.tsv) | 6 | 22 |  |  |  | 20 |
| [Reading the game's files](progress/functions/files.tsv) |  | 139 |  |  |  | 45 |
| [Drawing](progress/functions/drawing.tsv) | 267 | 241 |  |  |  | 399 |
| [Levels, objects and machines](progress/functions/levels.tsv) | 710 | 212 |  |  |  | 471 |
| **All 10,715 functions** | 4021 | 3175 |  |  |  | 3519 |

### Vexx

16 of 16 files are finished.

### Cameras

17 of 17 files are finished.

### Bosses

8 of 8 files are finished.

### Creatures

36 of 36 files are finished.

### Small games

7 of 7 files are finished.

### Links: what reacts to what

19 of 19 files are finished.

### Collision

16 of 16 files are finished.

### Animation and faces

11 of 11 files are finished.

### Particles and trails

33 of 33 files are finished.

### Sound

8 of 8 files are finished.

### Menus, display and saving

32 of 32 files are finished.

### Movies

4 of 4 files are finished.

### Reading the game's files

4 of 4 files are finished.

### Drawing

60 of 60 files are finished.

### Levels, objects and machines

68 of 68 files are finished.
<!-- functions:end -->
