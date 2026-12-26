# Next steps

Written on 2026-12-26 at the end of the first window of the night (until 6:10). The next window begins at 6:17 and should leave a main that builds and passes all
tests by about 8:00.

## Where everything is

Everything that is finished is in the local main. Nothing was pushed. Each track has its own worktree in `.claude/worktrees`:

| Worktree | Branch | State |
|---|---|---|
| `menus` | `port/menus` | the lead's; equal to main |
| `enemies` | `port/bosses` | the Sumo, and Yabu in three forms: merged |
| `hud` | `port/powers` | stone, wings and swimming: merged |

No branch has unfinished work.

In the main checkout four files have changes that are not from this work: `docs/notes/ps2-discs.md`, `src/files/tree_archive.cpp`, `src/files/tree_archive.hpp` and
`tests/tree_archive_test.cpp`. No merge may touch them.

## Done at the end of the first window

The powers and the bosses are merged. The first level was then played again from start to finish by a script, and that found two mistakes which no test had shown:
Vexx fell out of the level through its big door, and its last heart led to the hub and not to the Hall of Heroes. Both are repaired and have tests.
**So: play the first level again after each big merge** (the script of clip `33-scenes/06-whole-first-level-new-effects`).

## Next, in this order

1. **Second world from start to finish.** The first level can be finished; in Dragonsreach three of the four hearts can be
   taken, most of them in parts so far ([dragonsreach.md](dragonsreach.md)). Missing: the way up to the claw with heart #19, and the ways on foot without
   help. Then the next level in the same manner.
2. **The two targets in `ac3`** (`DummyEnemy.atr`): he strikes at their place, and nothing happens. The ropes in Rib City work.
3. **Rifts**: a closed one must be solid; a strip of ground is missing after one; the world behind it does not move.
4. **The display**: the bar for the power of the claws, the name of a world when he enters it, the heart for 100 shards after a restart.
5. **Links that do nothing yet**: `Rumble` (132 times), `RegSrng` (46, springs between objects), `jfeat` (27), `snd` (20), `Mesh` for other objects than Vexx (14).
6. **Bosses**: a fair win against the Sumo's fourth round and Yabu's first form; the other way out of the Sumo's level (to `Lower_Island`) was not tried; the bosses of the arenas are missing.
7. **Powers**: the last scene (`powerup_finale`), and the end of slow time when the wings go.
8. **Feel of the camera and the controller** with a real controller: only scripts have played so far.

## Needs the user

- A look at the port next to the running original. Nothing of tonight was compared with it: times, brightness and colours come from the code and the files.
- Playing with a real keyboard and a real controller.
- Whether to push, and what to do with the four changed files.
