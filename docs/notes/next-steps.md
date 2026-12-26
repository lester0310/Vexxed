# Next steps

Written on 2026-12-26 at the end of the first window of the night (until 6:10). The next window begins at 6:17 and should leave a main that builds and passes all
tests by about 8:00.

## Where everything is

Everything that is finished is in the local main. Nothing was pushed. Each track has its own worktree in `.claude/worktrees`:

| Worktree | Branch | State |
|---|---|---|
| `menus` | `port/menus` | the lead's; equal to main |
| `enemies` | `port/bosses` | Sumo, and Yabu in three forms: **see below** |
| `hud` | `port/powers` | stone, glide, swim suit: **see below** |

In the main checkout four files have changes that are not from this work: `docs/notes/ps2-discs.md`, `src/files/tree_archive.cpp`, `src/files/tree_archive.hpp` and
`tests/tree_archive_test.cpp`. No merge may touch them.

## First in the next window

1. Merge `port/bosses` and `port/powers`, if that has not been done: read the diff, merge main into the branch, build, test, look at pictures, then merge into main.
2. Play the first level from start to finish again with the merged build (the script of clip `33-scenes/05-whole-first-level`), because both branches change Vexx.
3. Record what looks different now.

## Then, in this order

1. **Second world from start to finish.** The first level can be finished; nobody has tried another one as a whole. Take Dragonsreach: list its hearts, play each with a
   script, and repair what stops him.
2. **The two targets in `ac3`** (`DummyEnemy.atr`): he strikes at their place, and nothing happens. The ropes in Rib City work.
3. **Rifts**: a closed one must be solid; a strip of ground is missing after one; the world behind it does not move.
4. **The display**: the bar for the power of the claws, the name of a world when he enters it, the heart for 100 shards after a restart.
5. **Links that do nothing yet**: `Rumble` (132 times), `RegSrng` (46, springs between objects), `jfeat` (27), `snd` (20), `Mesh` for other objects than Vexx (14).
6. **Feel of the camera and the controller** with a real controller: only scripts have played so far.

## Needs the user

- A look at the port next to the running original. Nothing of tonight was compared with it: times, brightness and colours come from the code and the files.
- Playing with a real keyboard and a real controller.
- Whether to push, and what to do with the four changed files.
