# Climbing: walls, bars and poles

Three separate systems of the original, and how the port has them. File names are those of Vexx Decompiled,
`src/game`. Numbers in brackets are the modes of the original.

| | Modes | What makes it climbable | Port |
|---|---|---|---|
| Walls | 42-49 | Triangle mark 4 or material mark 1 | `wall_hands.*`, `vexx_climbing.cpp` |
| Bars | 51-53 | Triangle mark 8 or material mark 4, from below | `vexx_climbing.cpp` |
| Poles | 73-81 | An object whose TYPE has the bit 0x20000000 | `poles.*`, `vexx_poles.cpp` |

All speeds that start a leap come from `jinx.atr`. The other numbers are constants of the program.

## 1. Walls

**Grab** (`GrabCliff`). Not if he can stand there: solid ground less than 0.9 below that is not climbable
itself. The touch must be inside of a triangle, not on its edge. His hands go 0.25 to each side if there is room. Speed
and direction do not matter. It happens

- when his body or the ball around his hands (radius 0.75) touches a wall in the air, but not in a high jump
  (`HandleWallCollision`), before the wall grab is tried;
- at the top of every jump, if something is 0.6 ahead of him, or from there 0.6 ahead and up (`AttemptCliffGrab`);
- when he hangs on a ledge and the stick is pulled back.

**A hand moves** (`wall_climber.cpp`, `CWallClimber`). It is a ball of radius 0.1. It goes around an inner corner of at
most 110 degrees and an outer one of at most 150. These are the limits 70 and 330 of the constructor, as cosines with the
sign turned. The other two, 85 and 185, are never used.

**Stick** (`player_climb_hands.cpp`): forward climbs up (42), or to a side if the stick is more than 0.5 there. Back by more
than 0.8 slides down at 3.7 (43). One hand after the other goes to where it is in the animation, but not farther than 0.7
from its shoulder. Notes in the animations tell which.

**At the top**, the hand finds no hold. If a marked ledge is there for both hands, he hangs on it
(`player_respawn_point.cpp`, `GrabTest`). Without a mark he cannot get over the edge.

**Leaps** (`player_climb_update.cpp`, `DoClimbingLeap`). The stick counts from 0.6.

| Stick | Sideways | Up |
|---|---:|---:|
| Up | 0 | 10 x 1.7 = 17 |
| Up and to a side | 10 | 10 |
| To a side | 10 | 5 |
| Down, also to a side | 0 or 10 | 0 |
| Not pushed | turns around and jumps off as from a wall: 12 up, 6 away | |

The settings for a diagonal leap (6 and 10, 4 and 10) are not used. In the air the wall pulls him (`LeapFindAndHugWall`). He
catches it as soon as the button is not held, so a short press brings him back to where he was.

**Delays** until the next grab: 0.1 s after a jump starts, 0.5 s after climbing, 0.2 s after jumping off. A try at the top of
a jump, or while leaping, does not wait for them.

## 2. Bars

`player_climb.cpp`, `player_climb_update.cpp`, `enemies_wallclimber.cpp` (`CClimberProbe`).

- He grabs when he finds something marked ahead of him or above, as with walls, and bars are within 0.8 above both of his
  shoulders (0.15 to each side). So he takes hold at the top of a jump, not on the way up.
- He hangs 0.8 below, by one hand. The stick (more than 0.5) moves him: the free hand goes forward at 5 per second, at most
  0.4 ahead of him. He turns to the stick; if it is more than 45 degrees to the side, at once.
- At the end of a bar he stays. If there is a wall to climb ahead, he grabs that. A hand without a hold for 0.4 s, or a way
  that is blocked for 0.2 s, makes him fall. The jump button lets go. Then 0.5 s without a new grab.

## 3. Poles

- Poles are 124 objects in 29 levels, all upright, most of them invisible. Length: their height scale. They do not stop him.
  No object has a TYPE of its own with this bit, so reading it from the types is enough (`vexxed::FindPoles`).
- In `ribcity`, `castle_interior`, `world3_ext`, `sundialworld`, `podling_garden` and the `level3` of world 6 they move or are switched off and on. He moves and turns with his pole, and falls when it is
  gone. Seen in `ribcity`, `world3_ext` and `level3`.
- **Grab** (`player_swim_boost.cpp`, `player_water_leap.cpp`): being less than 0.75 away is enough, on the ground 0.25.
  From above its top he lands on it.
- **Move** (`PoleIdleAdvance`, `PoleClimbAdvance`, `PoleDownAdvance`): both hands together at 3 per second, with two short
  rests in the animation on the way up. The stick to a side turns him around the pole, 360 degrees per second.
- **Top**: an animation carries him up, and he sits (76, 80). **Bottom**: at the ground he turns around and steps away; if
  the pole ends in the air, he falls.
- **Jump**: from the side 11 up and 6 away; from the top 12 up and up to 6 where the stick points. Not while sliding down.
  Then 0.25 s without a grab.

## 4. Different from the original

- In the first 0.25 s on a wall he moves smoothly to his place. The original waits, and moves him at once. (As at ledges.)
- **Leaving a wall and coming back.** After a jump without a direction, the original lets him turn by only 30 degrees a second, so he never
  comes back. In the port the stick brings him back, quicker than in other jumps, and the wall pulls him as in a leap.
- **A button that is held too long.** The original catches the wall only when the button is released. The port also does it at the top.
- **He keeps the speed of a net that moves** when he leaps or jumps off it. The original does not add it.
- **The camera** goes behind him while he climbs, unless the player has moved it in the last 1.5 seconds (`FollowCamera::GoBehindClimber`). The
  original has nothing for this: his speed is 0 while he climbs, so its rules leave the camera below him and at his side.
- When he steps off a wall onto the ground, the port moves him 0.11 away from it, because his body needs more room there.
- The step away from the foot of a pole is a push at speed 6 that the ground brakes. The original keeps it for 0.2 s.
- Several poles at one place: both take the last one, but the original raises him by 0.3 for each.

## 5. Tried in the levels

With a player who pushes at random, 30 seconds each:

| | Levels | Tries with room | Grabs | Could not get off | Through a surface |
|---|---:|---:|---:|---:|---:|
| Walls and bars | 17 | 2,173 | 2,000 | 0 | 1 |
| Poles | 29 | 702 | 698 | 0 | 0 |

275 of the 2,000 were still climbing after 30 seconds, and all of them got off with the jump button. The one case is 4 cm in one step of sliding down a wall in ac1. While he holds on to a wall, only his head stops him, also
in the original. Of 698 climbs up a pole, 550 reach the top; at the other 148, a ceiling is in the way.

**His arms** (2026-12-26, `HoldOn` in `src/animation/pose.cpp`) follow `ClimbingArmIKResolve`: the glove starts a fifth of the way from the shoulder
to the hold and points to it, the wrist is at two fifths of the rest, and the fingers follow the animation. The arm gets shorter or longer with it.
Until then the port kept the length of the arm and bent it at the glove. His holds are close to his shoulders, so the elbows went far
to the sides, and the gloves were open next to the arms. One difference: the original turns the glove by the direction of the arm alone, which makes it
spin when the hand is right above the shoulder. In the port the back of the hand always looks away from the wall.

**Nets that move** (2026-12-26). All five rocks with nets in ac1 do. The hands of the original remember a place on the object (`CWallClimber`,
`CShimmyProbe`); the port's remembered one in the level until then, so he stayed in the air while the rock went away. Now he, his hands and the
camera move with it (`Vexx::HeldObject`, `Play::Carry`), also at ledges and bars. Measured with the machines of the level running:

| | Before | After |
|---|---:|---:|
| Leaps and jumps at the five rocks that end on the rock again | 3 of 118 | 340 of 343 |
| Off and back with only the forward key, same rocks | 56 of 158 | 183 of 211 |
| Off and back at walls that do not move, 9 levels | 35 of 516 | 484 of 516 |
| The camera is closer than 1.5 while he climbs | 11.5 % | 2.2 % |

The second row was first measured when he already moved with the rock. "Before" stops at the first jump that fails, so it has fewer tries.

## 6. Missing or open

- Sounds that belong to the change of a mode, and not to an animation, were not
  looked for.
- Which hand a pole starts with is inferred: the original keeps the one of the last climb.
- None of this was compared with the running original side by side.

## 7. Rules from the audit of 2026-12-30

The port had these differently (`plans/audit-2026-12-30.md`, section 3). `TestClimbingRules` in `tests/movement_test.cpp` checks each.

- **The attack button lets go** of a wall and of bars (`CheckForDropFromWall`): 3 m/s away from it, the time of the fall starts at 0,
  and for 0.5 s (a setting without a name, at 808 of the landing group) he cannot attack in the air. While a hand moves on a wall,
  only after the first 0.25 s.
- **Room below him.** A wall that he only touches (`HandleWallCollision`: `GrabCliff(..., 1.0f)`) is not taken if he could stand
  within 1.9 below his middle. A wall he reaches for, as in a leap, needs 0.9 (`JinxCanStandHere`).
- **From a wall onto bars** he turns around and keeps that direction (`unknown3616`), but only until the first swing ends
  (`MonkeyBarForwardExit`). After that the stick turns him as on any bars.
- **Ledges ask for no mode** (`GrabLedge`, from the ball around his hands): not rising, not as stone, no delay. So he takes one
  while he glides, and keeps the wings, and in the jump that cancels an attack. The port does this in those two; other attacks in
  the air still take none.
- **Gliding takes no net and no bars**: its modes lack the flag 0x4000000. Into a wall he turns around and loses the wings.
- **Pulling up** (`LedgePullupAdvance`): after 0.2 s, something solid that touches him throws him back, 5 away and 5 up. The port
  looks only for what is over his head, because its pull-up does not collide.
- **Poles** are looked for in every mode but flying, unless he is on one, dead, carries something, or the delay runs: 0.25 s after
  a leap or a step off, 0.5 s after a blow or fire. So a leap from one pole can end on the next on the way up.

Still open:

- On bars the original's carrier is the object of his left wall hand (`CheckForSpecialCarrier`), which is stale there. The port
  carries him with the bars, which is what the moving bars need. Kept on purpose.
- The reach on bars is 2.5 only after the first swing in the original; the value before it was not found. The port uses 2.5 always.
- In the original a ledge lets him go when anything but its own object touches him (`HandleCollisionToActor`, mode 38). The port
  has no touches while he hangs.

