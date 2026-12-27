# Cheats and debug modes left in the game

For later: what the original game still contains, and what the port has to do to offer it. It is a summary of
`analysis-notes/sessions/2026-12-25-cheats-and-debug-modes.md` in
[Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled), which has the full details.

**Nothing here was tried in the running game yet.** The rows marked "checked" were compared with the decompiled source
again on 2026-12-25, for this project. The addresses are those of the European GameCube version (`GJXP51`).

| What | State on the GameCube | How to turn it on | Checked |
|---|---|---|---|
| God mode | complete | `m_bPlayerIsInvincible` (0x802A7A00) = 1 | yes |
| God mode that goes into the save file | complete | item 130 of `Game.hst` = 1 | yes |
| Fly mode, through walls | complete | `lbl_802A7A04` = 1, then press L and R together | yes, except for the buttons |
| Creatures do nothing | a switch in the code of several creatures | `m_AllCreaturesAreBrainDead` = 1 | found here; not in the original notes |
| Bungie-head, Balloon-head | only the names (`Cheat.hst`, items 1 and 2) | nothing to turn on | no |
| Debug menus, level select, test bot | removed; still in the PS2 version | must be written again | no |

The game that was sold never turns any of these on, and no secret button code was found.

## God mode

`HandleDamage` of the player ignores all damage while the variable is not 0. Creatures and the blast bug read it too.
Prefer the variable to the item of `Game.hst`: it covers more places and does not change a saved game. Falls, and
other ways to die that do not go through `HandleDamage`, were not looked at.

## Fly mode

It is mode 27 of the player (`FlySetup`, `FlyAdvance`, `FlyExit`). It turns off collision and stepping, and the player takes no
damage in it.

| Input | Effect |
|---|---|
| L and R together | Start or stop |
| Stick | Move |
| R / L | Up / down |
| B held | 4 times the speed |
| A held | Move along the axes of the world |

**It does nothing with full power:** `HandleFlyModeJustStarted` stops if `VexxPowerLevel` is not smaller than `VexxPowerLimit`.
The port should leave out this condition, or explain it to the player.

The camera of `vexxed --level` already uses R and L for up and down, but A for 4 times the speed.

## What to do in the port

1. **God mode, Fly mode, Brain-dead creatures & Infinite claw power (done on branch `port/pc-features`):**
   - Implemented in `src/game/cheats.hpp`, `src/player/vexx.hpp/.cpp`, `src/player/vexx_hurts.cpp`, `src/player/vexx_modes.cpp`, and `src/creatures/creatures.hpp/.cpp`.
   - Accessible in-game via the **Cheats** tab (press **L / R** in **Options → Graphics** or **Pause → X**) or via CLI flags `--god` and `--fly`.
   - Never saved to `settings.txt` or `Game.hst`. Fly mode works even at full claw power (`L+R` on controller, `N` on keyboard, or direct **Fly now** toggle).
   - Covered by `tests/cheats_test.cpp`.
2. **Level select:** needs a new menu. The one of the PS2 version showed levels, player states, frames per second and more.
3. **Bungie-head and Balloon-head:** new code. What they should look like is a guess.
4. **Live verification:** test each toggle in-game against enemies, falls, and walls.
