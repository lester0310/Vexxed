# Attacks and Vexx's own effects

How the original attacks work, and how the port has them. File names are those of Vexx Decompiled, `src/game`. Numbers
in brackets are the modes of the original.

## 1. What the button does

`AttemptToHandleActionButtonPress` (`player_claw_slash.cpp`). A press that comes too early waits up to 0.3 s.

| He is | Then | Port |
|---|---|---|
| standing or moving | slash (57) | `Slash1` |
| in the first slash, after 0.18 s | second slash (58) | `Slash2` |
| in the second slash, after 0.26 s | third slash (59); after 0.45 s he charges a smash (212) | `Slash3`, `Charge` |
| in the third slash, after 0.9 s | first slash again | `Slash1` |
| in a smash (60), after 0.32 s | launch (62) | `Launch` |
| in a strong smash (213), after 0.32 s | uppercut (61) | `Uppercut` |
| crouching | uppercut (61) | `Uppercut` |
| in the air | kick upwards (91), once in each jump | `FlareKick` |
| falling for 2 s or more | dive (92), then stuck in the ground (115) | `Dive`, `DiveLand` |

**Charging:** if the button stays down until the animation 212 ends, he holds the smash (214). Released before 1 s it is
the normal one (60), later the strong one (213). After 1.5 s it starts by itself.

**Crouch in the air** is the ground blast (56), if nothing solid is within 0.4 below his feet. Within 0.1 s after a jump it
is the high or far jump instead. **Jump** ends an uppercut that has become slow, or a dive (98).

These times and speeds come from `jinx.atr`; `VexxSettings` reads them.

## 2. How he moves

- **Slashes** turn him at once towards the stick, by at most 90 degrees. The animation carries him forward: the port reads
  this way from the animation and moves him with it, so that walls still stop him.
- **Uppercut:** the animation carries him up as well, about 3.75.
- **Kick:** 18 up, three times the gravity on the way up, no speed to the side at first.
- **Ground blast:** he stops in the air for 0.5 s (not the 0.33 s of `jinx.atr`) and sinks a little. At 0.533 s he shoots down, and this pushes him up with a speed of 8; only
  then he falls. The push is not in the code but in `jinx.atr`: a link of the animation sets the channel 20, his speed upwards (`ReadRecoil`).
  the camera looks 1.5 lower meanwhile (`DesiredLookAtYCoordinateOffset`), and its picture gets wider (the events of the animation).
  The blast itself is a particle, `jinx\ground_blast\collision_sphere_explosion`, that starts at 0.567 s and flies down at 30 a second for 0.25 s.
  Where it touches something, its links hit everything within 2.5 with a damage of 1 (`jatd`: 6 back, 3 up). `src/player/ground_blast.hpp` does this by hand.

## 3. His effects

`jinx.atr` has a list of links for each animation (`link_lists`), which start effects at certain moments, and links that
wait for a change of the mode, such as the light around his hands in a double jump. `LinkRunner` runs both. The effects
sit at hot points, such as his hands and feet, and move with his bones. `ModeName` gives the names of the modes.

A blow shows two things that belong together: the curved blade of the glove (`sword_glove.par`, a gray model at the hot points
`glove_left` and `glove_right`, for 0.8 seconds), and a weak trail between the claws and the palm (`punch_01`, `swipe_2_l` and others),
of which each part is gone after 0.075 seconds. The blade must stay on the glove, although its particle does not follow a parent.

The jumps are a pose of only two pictures that repeats. Their effects start once, when the pose begins. **Open:** whether
the original does exactly the same.

## The stabs (Fury, 220-223)

- They begin when the button is pressed again within 0.18 s of the first slash, and that slash has hurt a creature that is still alive, nearer than
  1.75 and less than 75 degrees to the side. The left and the right hand take turns. Each stab lasts 0.11 s and 0.06 s more.
- They go on as long as the button is pressed at least every 0.2 s, but for 12 stabs at most. Then comes the last one, which strikes like a third slash.
- The creature (mode 11, `StunnedByFury`) is held 0.8 in front of him, and 0.35 (`cfapyo`) below his middle. Only it is struck. Even without health it
  dies only after the last stab, once it has landed.
- What is stunned or held is not in his way (`CommonStunSetup` turns its contact with him off; only a Boulder Dasher that stands stunned turns it on
  again). Until 2026-12-31 a large creature that he held pushed him back at 6 a second, further than his stabs carried him forward.
- He can jump out of them, or kick up with the crouch button.

**Slashes aim.** After each attack he remembers the nearest stunned creature within 5 and 60 degrees (`fMaxTargetRadius`, `fRange`). If the next slash comes within
1.5 s, it turns him to it and not to the stick.

A creature has no time of safety after a hit: each blow of a combo takes health. `hstime` is in the files of many creatures, but `CCreature::Setup` sets the
time to 0 for every one of them, so only Vexx has it.

## The fire of the claws (240, 210, 211)

`CVexxFireBallMode` in `PlayerAttack.cpp`, in the port `ClawFire` and `UpdateClawFire`. The button is R on the controller (`0x80` in the table of his
buttons, INFERRED from the crouch button L beside it, `0x20`), and `G` on the keyboard, which the port chose.

- With full power (`game.hst` 96 has reached 97) the button lights the claws. He stands still for the length of the animation; then 98 is 1. Pressed again, it puts them out.
- Burning costs 25 of the power in a second, and each ball 25 more. Without power the claws go out.
- While they burn, attack throws a ball instead of the first slash, and in the air instead of the kick (10 up instead of 18). At most one in 0.25 s.
- **Aim:** the nearest creature within 40, and 40 degrees to each side, up and down. He prefers those that were not among his last ten targets.
- **Flight** (`CTracker`): 20 a second, straight to 0.3 above the target, in a small spiral that turns twice a second. It is gone after 4 s, or when it hits something.
- It takes 3 health, for bosses nothing. It does not count as a blow of Vexx: it does not push or stun, and guarding and shells do not help.
- His links make the flames (`gauntletcharged.atr`); as with the wings, the port does it itself. They stay in the next level, which the original may not do.
- `AttemptToHandleMightyGauntlets` can also do a **great blast** (242) while he crouches, but only if a value of the game is not 0. It is set to 0 at two places and
  to nothing else, so it cannot happen.
- After each ball his left arm points at the target for 0.5 s, or straight ahead (`ActualArmTrackEnemyCallBack`, `VexxPosture::PointAt`), but never
  more than 60 degrees to a side.

- **At an edge** the three slashes do not carry him forward: if nothing to stand on is half a unit in front of him and up to 1.5 below, he slashes without moving
  (`UpdateBattleCamTargets`, a guessed name; only the modes 57 to 59 have the flag 0x40000).

## 4. What is missing

- **Hits.** The animations also say when and where an attack hurts (`jatd`). Four kinds of enemies are hit by it, see [creatures](creatures.md). Things cannot be broken yet.
  Shaking of the picture and of the controller is missing too.
- The attacks of his suits.
- **The dash uppercut** (191), an uppercut while running, is done: he dashes ahead at up to 35 for 0.3 s. Its three numbers are only in the code
  (`PlayerParms.cpp`), not in the files of the game.
- None of this was compared with the running original game yet.

## Where a blow is

The event `jatd` in the settings of Vexx begins a blow. `radi` is the size of its ball, and `t` how long it lasts.

- With `dx`, `dy` or `dz` (nearly all have them) the ball is there, measured from Vexx, and the hot point `hpx` does not matter. It stays at this place of the level until `t` is
  over or his mode changes. Who comes into it is hit, too, but everybody only once by each attack. See `src/game/lasting_blows.hpp`.
- Without them it goes with the hot point: it also hits what is between its places in two steps of the game. Only the kick in the air is such a one.
- `ocr` is the size of a smaller ball, which goes from Vexx, or from the last blow, to this one. If something solid without health is in the way, he is thrown back
  (`pbb` 10 a second, over in `pbbd` 0.2 s), and his link for the attack kinds of `JHit` with the kind 16 makes sparks and a sound.
- A creature that is hit but not hurt, like one that guards, throws him back in the same way.

Until 2026-12-26 the port added the offset to the hot point of the hand. Checked in `ac3`: the sparks at a wall, no wall in open ground, hits on creatures.

## Rules from the audit of 2026-12-30, section 4

The port had these differently (`plans/audit-2026-12-30.md`). Tests: `TestKindsOfHarm` in `tests/platforms_test.cpp`, and the stabs,
the stone and the leap in `tests/movement_test.cpp`.

- **Flinching** comes only from the touch of a creature (`CCreature::BounceThisAndPlayer`, which `HandleDamage` also calls for
  damage of kind 0 from a creature). A region, a spike or fire of kind 0 takes health and no more.
- **The lunge of a stab** (`FuryAttackAdvance`): `SetVelocityOverride(forward * 15, 0.1, 1)`. It is added to his own speed and gets
  evenly slower, so each stab after the first carries him 0.625, not 1.5.
- **Death by shock**: the shock is the suggested death mode, so he is shocked for `fShockedTime` first and dies after it
  (`ShockedAdvance`), in the air with the fall of the dead.
- **Shock in `podling_garden`**: there, and only there, a shock counts like a fall or a crush. It gets through the moment after a
  hit, the protection of a link, the stone and the cheat, and ends that protection.
- **As stone** he has no attack, except the dive after a fall of `fMinTimeBeforeSwanDiveAllowed`.
- **After a leap along a wall begins**, the attack button does nothing for 0.1 s.
- **Out of the ground blast and the high jump** a landing is just standing, with no hard landing (`HandleFootSphereCollision`, cases
  56 and 85). No test reaches this: the blast pushes him up before it ends, so he lands from the fall after it.

No difference after all: falls, crushing and quicksand end the protection of a link in the original too (they are the kinds that
`HandleDamage` treats as a knock).

