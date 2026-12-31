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

While he has a power, a saved value is 1: `game.hst` 49 for stone, 50 for swimming, 51 for the wings. The links of his modes `get_..._powerup`
and `lose_..._powerup` set it, and the levels ask for it: the crystals around hearts break only when he runs into them as stone. The port
has no `lose_..._powerup` modes, so `LosePowers` in `vexx_effects.cpp` starts their links as soon as the power is gone.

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
- What he touches dies, except bosses.
- Nothing hurts him, except what also hurts just after another hit: being pressed, quicksand and falls (`HandleDamage`).
- While the rock closes around him, or while he gets another power, nothing hurts or moves him in the port. In the original a hit throws him out of
  the rock, which goes on without him.
- Water does not carry him (`EnterWater`): he walks on the ground below, without needing air. His density is 5, so the water takes a fifth
  of his weight. When the power ends there, he swims.
- Above the usual speed he has an animation of his own, `stone_run`.

The event `Mesh` changes his model. The one of stone has the same bones, so all animations fit, but no face that moves. The port
reads the models that the links of the level name when the level begins. The rock that closes around him before is an object
that the links make (`SpawnActor`, `RockShell.atr`); its animation starts when it appears.

## Glide

Taking the wings throws him up: the links of `Jinx_Power-Up.anm` push him from 1.03 s on with a speed of 10 that fades within 2.2 s, and
forward at 2.97 s. After 3 s he glides (`GetGlide` in `vexx_hurts.cpp`). So he starts in the direction in which he took them.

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

A power that he takes for the first time opens the menu that saves the game (`ingamesave`), like a heart. Only a heart then leads
to the hub: value 56 of `game.hst` says that he carries a new one. The port once went to the hub after both.

The wings are an object (`GlidePowerUp.atr`) that Vexx's own links make, fix to his hot point `GlideMount`, and remove. The port
does not follow these links for him; `MoveWings` in `vexx_part.cpp` does the same, and tells the wings `RemoveGlidePowerup` at the end, so
that their own links let them fade.

## Swimming

| under water | usually | with the power |
|---|---|---|
| force of the strokes | 2000 | 3800, `fPowerupMaxUnderwaterSwimForce` |
| turning, slowly and at full force | 90 to 180 | 125 to 350 degrees per second |
| up and down, part of the way in each step | 0.01 to 0.025 | 0.009 to 0.1 |

- He needs no air (`UpdateDrowningTimersAndApplyAnyDamage`), and the display for it stays away.
- When he swims up through the surface, he shoots out of the water (`WaterBurstLeapSetup`): at 28 with full force, at least at half of
  that. If he comes up steeper than 45.5 degrees, only upwards. For 0.25 seconds he cannot steer, and at the top he dives back in.
- His animations are the usual ones; `jinx.atr` has none for the modes `UNDERWATER_SWIM_..._POWERUP` of the code.

The link `Set` with `on=8192` protects him from harm, and `off=8192` ends it. The links of this power use it because the water of the
igloo is so cold that it kills (`ad_dk` 3). Scenes and doors in other levels use it too. What presses or crushes him, quicksand and falls
still hurt, and end it (`HandleDamage`).
His own links in `jinx.atr` use it as well: each slash and the uppercut protect him for a part of the animation. `VexxEffectHost::Happen` passes
their `Set` on to the level's links for that.

`on=262144` (0x40000) makes him a target of creatures, and `off` ends that: for the first 5 s of each level, during hint texts and the scenes of
hearts, nobody comes for him, an attack that has begun ends, and no touch hurts (`CCreature::IgnoreThisTarget`, in the port `Prey::isTarget`).

The game hardly uses this power. One place is in `igloo_inside_bak.atr`, whose platform (`Powerup_Platform_Water.atr`) is not on
the disc, so there is no countdown either. The other is in `world6.atr`, for a value of `World6.hst` (36) that no `Hist` link of a level sets.
To try it:

    vexxed game.rvz --level 'data\levels\world6\final\level1\igloo_inside\igloo_inside_bak.atr' --play --from -0.37,1.7,-57.37,0 --value game,70,1

## Not compared, and missing

- Nothing here has been compared with the running original.
- The camera follows him in the air as in a jump. In a steep dive he gets far away from it.
- In the igloo the links also throw him into the water, with the modes `nudged_intentional` and `swan_dive`. The port does not know them as orders;
  there he falls into the water because the platform is missing.
- When Vexx loses the wings, `TakeLostGlide()` triggers `LevelTime::Stop()` in `src/scene/vexx_effects.cpp`.
- The port has a `powerup_finale` animation for the last scene. It still needs checking during a playthrough.
