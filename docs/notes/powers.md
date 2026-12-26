# Powers

At a few places Vexx gets a power for a short time: he is made of stone, has wings, or swims like a fish. The rules are in
`PlayerObject.cpp` of Vexx Decompiled (`m_powerup`: 1 wings, 2 stone, 3 swimming), the numbers in his settings
(`jinx.atr`), and everything around it in the links of the levels. In the port: `src/player/vexx_powers.cpp`.

## How he gets and loses one

A link sends him the event `Change mode` with `get_stone_powerup`, `get_glide_powerup` or `get_swim_powerup`. He stands still
for the length of the animation, and has the power when this mode ends, also if something else ends it: the links of the
stone send `fall` after 5.1 seconds. `lose_powerup` takes it away at once. In the levels a countdown does that
(`Jcntdwn`, see [hud.md](hud.md)), and he also loses it when he dies.

Most places ask for a value of the saved game first, for example 69 for the stone in Dragonsreach. Without it, there is only a
text. To try it: `--value game,69,1`.

The original plays his usual animation of standing once after `lose_powerup`, before he can move. The port lets him move at
once; the links of the stone do the same with the mode `idle`.

## Stone

| | usually | stone |
|---|---|---|
| fastest | 6 | 12, `fStoneMaxHVelocity` |
| from standing to that | 0.65 s | 2 s, `fStoneAccelerateToFullRunTime` |
| gravity | 1 | 1.6, `fStoneGravityScale` |
| steering to the side in the air | 1 | 0.25, `fStoneSideAirContAttenuate` |

- He only has the simple jump. When he jumps he is at most as fast as usual, 6, but when he falls he can be faster again.
- He cannot attack, and does not hold on to ledges. Nothing in the code forbids walls, poles and bars, so the port allows them.
- Nothing hurts him, except what also hurts just after another hit: being pressed, quicksand and falls (`HandleDamage`).
- Water does not carry him (`EnterWater`): he walks on the ground below, without needing air. His density is 5, so the water takes a fifth
  of his weight. When the power ends there, he swims.
- Above the usual speed he has an animation of his own, `stone_run`.

The event `Mesh` changes his model. The one of stone has the same bones, so all animations fit, but no face that moves. The port
reads the models that the links of the level name when the level begins. The rock that closes around him before is an object
that the links make (`SpawnActor`, `RockShell.atr`); its animation starts when it appears.

## Glide

With wings he glides as soon as he falls, or at the top of a jump, if nothing is within 3 below him
(`ShouldBeginGliding`, `fGlidingMinGroundClearance`). It works like an airplane (`GlideAdvance`):

- The stick forward is down, up to 80 degrees, and makes him 24 faster in each second, up to 40. Backward is up, and slower
  by as much. Without the stick he goes back to at least 10. With speed from a dive he can climb, but not for long.
- Level or down, he sinks at least at 2.5. Half of his weight pulls him.
- To the sides he turns by 100 degrees per second and lies on his side, up to 50 degrees.
- More than 40 degrees down is the mode `glide_dive`, more than 40 up is `glide_brake`. The wings do the same.
- An attack is the flare kick, after which he glides on; crouching is the ground blast.

The wings are gone when he stands on the ground, touches water or a pole, or flies into a wall. From the wall he turns around and
falls (`HandleWallCollision`). At the platform in Dragonsreach the countdown is 20 seconds: `--value game,71,1`.

The wings are an object (`GlidePowerUp.atr`) that Vexx's own links make, fix to his hot point `GlideMount`, and remove. The port
does not follow these links for him; `MoveWings` in `main.cpp` does the same, and tells the wings `RemoveGlidePowerup` at the end, so
that their own links let them fade.

## Not compared, and missing

- Nothing here has been compared with the running original.
- The camera follows him in the air as in a jump. In a steep dive he gets far away from it.
- TODO: when the wings go, the original also ends a slow time of the level (`LoseCurrentPowerup`).
- TODO: `powerup_finale`, the mode of the last scene.
