# Next steps

Written on 2026-12-26 at the end of the second window of the night (6:17 to about 8:00).

## Where everything is

Everything that is finished is in the local main, which builds and passes all 67 tests. Nothing was pushed, and no branch has unfinished work. The worktrees `menus`,
`hud` and `enemies` in `.claude/worktrees` are merged.

In the main checkout four files have changes that are not from this work: `docs/notes/ps2-discs.md`, `src/files/tree_archive.cpp`, `src/files/tree_archive.hpp` and
`tests/tree_archive_test.cpp`. No merge may touch them.

## Done after the user played it on 2026-12-26

All seven findings are repaired: the bridge moves, Vexx is seen in the paintings, he lies on the slab in the first scene of the Hall of Heroes, the training doors
show what is behind them, scenes hold him, the camera goes around him when he takes a heart, and he can stab an enemy again and again ([attacks.md](attacks.md)).

Since then: the hour goes from level to level and opens the gates of the sundials ([sky.md](sky.md)), with full power the claws throw fire ([attacks.md](attacks.md)), pillows, drums and conveyor belts work, Vexx pushes doors open, and he can use things: the chest in the Leviathan gives its heart now ([links.md](links.md)).

## Done in the second window

- All 74 levels in which Vexx can play start and run for ten seconds.
- Two kinds of small games: falling tiles and rings ([minigames.md](minigames.md)). The texts and pictures that levels show on the screen, such as the map of the ruins.
- The stick follows the camera that is shown.
- Dragonsreach: crystals break, the warp pads carry him, a new power does not end the level ([dragonsreach.md](dragonsreach.md)).
- Rifts, the invisible targets in Timberdale, the name of the world, the power of the claws, small movements while he stands.
- Sundials ([sky.md](sky.md)), the vibration of the controller, and the option for mono.

**Play the first level again after each big merge** (the script of clip `33-scenes/06-whole-first-level-new-effects`), and one small game.

## Next, in this order

1. **Dragonsreach on foot**: the heart on the claw can be taken from the last signpost. Open are the way up to the warp pad and the ways to the balloon and to the six
   jars ([dragonsreach.md](dragonsreach.md)). Then the next world in the same way: list its hearts, play each, repair what stops him. This finds what is missing: the
   pillows and conveyor belts were found so.
2. **The six sundial levels on foot**: their gates open and their hearts work ([sky.md](sky.md)), but the ways to the hearts were not walked.
3. **The two hard small games** (`w5_minigame_tdrophar`, `w4_minigame_tosshard`) were not won yet. The fight in `w6_minigame_fighthar` is only a leftover of the
   original, without rules and without a way to it ([minigames.md](minigames.md)).
4. **The claws' fire**: his right arm does not point at the target yet.
5. **Links that do nothing yet**: `snd` (loudness of the kinds of sounds), `Shadow`, `PlayPG`, `jtimer`. Each is used by one or two levels. `Display message`, `MorphExpr` and
   `PostMB` were only seen with a test program that sends them: the Sumo's level shows them in his last rounds.
6. **Bosses**: a fair win against the Sumo's fourth round and Yabu's first form; the bosses of the arenas are missing.
7. **Powers**: look at the last scene (`powerup_finale`) after a won fight, and the end of slow time when the wings go.
8. **The first start**: a window to choose the disc image, and taking the files out of it.

## Needs the user

- A look at the port next to the running original. Nothing was compared with it: times, brightness and colours come from the code and the files.
- Playing with a real keyboard and a real controller, also for the vibration and for how hard the small games are.
- Whether the name of the world may lie over the bars for the claws, as the files say.
- Whether to push, and what to do with the four changed files.
