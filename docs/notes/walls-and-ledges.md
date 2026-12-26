# How Vexx grabs walls and ledges in the original

25 December 2026, from Vexx Decompiled at `c60072fc`, the player's settings (`jinx.atr` as text) and the disc.
Nothing here was measured in the running game.

How sure each point is:

- No mark: **read** directly in the code, the settings or the program's data.
- **(inferred)**: follows from what was read, or rests on a guessed name or meaning.
- **(open)**: not determined.

File names are those in `extern/vexx-decompiled/src/game/`. Many names there are historical and misleading.
Units: distances in level units, speeds per second, angles in degrees unless noted.

## In short

There are three separate systems:

| System | Modes | Needs a mark on the surface? | What he can do |
|---|---|---|---|
| Wall grab and wall jump | 82, 83, 84 | No. Any steep wall, unless marked "no wall grab" | Holds for 0.25 s, then jumps off or falls |
| Ledges | 38-41 | Yes, "ledge" on the top | Hangs, shimmies, pulls up, drops |
| Climbable walls | 42-49 | Yes, "climbable" | Climbs, slides, leaps |

Monkey bars (51-53) and poles are other systems and are not covered.

## Basics

- 60 steps per second. Gravity 9.8 x 2.85 = 27.93.
- Forward is local -z. The body centre is 0.62 above the soles.
- Stick: `m_stickX` > 0 is right. **`m_stickY` < 0 is forward or up, > 0 is pulled back or down**
  (`fn_8017722c.cpp`, `HandleJoystickMovementAxes`, dead zone 0.3).
- A button press waits up to **0.3 s** (`fPLAYER_BUTTON_PRESS_DECAY_TIME`) until a mode uses it
  (`fn_8017fe1c.cpp`, `UpdatePendingButtonPresses`). Only the oldest waiting press is tried in each step. So A pressed
  shortly before he touches a wall also makes the wall jump, unless something used it first (inferred).

### His collision balls

`fn_80167990.cpp` (`InitializeCollisionSpheres`), `fn_80199978.cpp`, `fn_8017fa6c.cpp` (`SetCollisionForMode`).

| Ball | Centre from the body centre | Radius | Solid |
|---|---|---:|---|
| 0 feet | (0, -0.32, 0) | 0.3 | yes |
| 1 middle | (0, -0.02, 0) | 0.3 | yes |
| 2 head | (0, 0.26, 0) | 0.3 | yes |
| 3 grab | (0, 0.51, 0) | 0.75 | **never**; it only reports what it touches |

In modes 38-40, 42-47 and 49 only the head ball is on, with radius 0.21. Modes 41 and 82-84 use all three body balls.

### Marks on surfaces

| Mark | Face (`CFace::m_flags`, port: `Face::Kinds()`) | Collision material (`CMaterial::m_flags`) |
|---|---:|---:|
| Ledge | 2 | 2 |
| Climbable | 4 | 1 |
| Monkey bar | 8 | 4 |
| Slippery | 0x10 | 8 |
| No wall grab | 0x20 | - |

Either mark is enough (`fn_80199054.cpp`, `IsCollisionClimbable`, and the ledge test below).

**The collision material is not the material that is drawn.** It is a text list in the part `MTRL` in
FILE > COLL, beside STAT, with lines such as `*Flags = 2` (`collision_octree_load.cpp`, `material.cpp`).
A face names its material by number, starting at 1 (`collision_octree.cpp`, `SetMaterial`).
The port reads the friction and `Flags`. Flag 8 there means slippery, like 0x10 of a face (`SlidesOnSurface`).

Counted on the disc, 1,305 collision models with 937,750 triangles:

| Mark | Triangles by face | Triangles by material |
|---|---:|---:|
| Ledge | 21,531 | 1,125 (79 have both) |
| Climbable | 1,102 | 182 |
| Monkey bar | 407 | 574 |
| No wall grab | 2,144 | - |

220 models have ledges. Most ledge triangles are flat tops: 18,693 of 22,577 have a normal y above 0.7071.
Only about 11% of all such flat triangles are marked, so **most edges in the game cannot be grabbed**.

### Modes that may grab

Flags in `m_ModeTable__13CPlayerObject` (.rodata 0x80277FAC, 32 bytes for each mode).

| Flag | Meaning | Modes |
|---|---|---|
| 0x2000000, 0x4000000 | Wall grab; climbable wall | 28 jump, 29 double jump, 37 long jump, 30 fall, 31 jump from slide, 32 fall from slide, 83 wall jump, 84 wall jump fall |
| 0x10000000 | Grab ball is on (ledges) | The above, and 33-35 glide, 48, 79, 81, 82, 85 high jump, 98 cancel jump, 100, 101 |

So **the high jump (85) cannot grab walls, but it can grab ledges.** After its top he is in mode 30, which can grab walls
for 0.12 s.

### What happens on a contact

`fn_801766c0.cpp`, `HandleCollisionToActor`:

1. Every contact sets `unknown2824` to 0.05 and ends any loss of air control.
2. If |normal y| < 0.7071 (45 degrees; `fn_80197078.cpp`, `SurfaceIsWall`), it is a wall. Then
   `HandleWallCollision` runs (`fn_8017da74.cpp`): first climbable wall, then wall grab, then other things.
   This also runs for the grab ball.
3. If that did nothing, the grab ball touched an **edge** (`m_targetEdge` >= 0), and he is not in 38-41: `GrabLedge`.

The grab ball reports the first contact with **each object** in the step, for the distance he really moved
(`scene_level_management_suite.cpp`, `HandleGhostCollisions`). So one level model gives at most one contact per step.
It also reports the object that stopped his body.

Consequence (inferred): the grab ball reaches 0.75 and the body 0.3, so a wall grab can start up to about 0.45 before
the body touches. The four rays below also have length 0.75. This should be measured.

## 1. Wall grab and wall jump

### When he grabs

`fn_8017cc58.cpp`, `ShouldGrabWall`. All must be true:

| Condition | Value | Setting |
|---|---|---|
| Mode allows it | see above | mode flag 0x2000000 |
| The wall is a level part or object | kind 2 or 0x100, not 0x20 | |
| Not on the ground, carries nothing | | |
| In a falling mode (30, 11, 33-35, 84): time in it | <= 0.12 s | `fwalljumpafterstartingfalltimewindow` (match by order is inferred) |
| Stick | not centred | |
| Real horizontal speed in the last step | >= 2 | `fWallJumpMinVelocityToExecute` |
| Vertical speed, up or down | <= 5 | `fWallJumpMaxYVelocity` |
| Updates in a row without a body ball at a wall | >= 10 | `unknown2464` > 9, counted in `player_ledge_grab.cpp`, `Update` |
| Slope of the wall | \|normal y\| < 0.7071 | test 2 above |
| Marks | not 0x20, not climbable | |
| Four rays of 0.75 into the wall, along its real slope | all hit | `fn_8017c96c.cpp`, `FeelAboutForWallGrabSuitability` |
| Stick direction . flat normal | <= 0 | |
| Velocity . normal | < 0 | |
| Angle between forward and the wall | <= 60 | `fWallJumpMaxAllowedAngleFromWallNormal`; `fn_80179810.cpp` |

The rays start at centre + (0, 0.26, 0), 0.3 to the right, 0.3 to the left, and centre + (0, -0.32, 0).
So narrow posts and low walls do not work.

**A bug in the original:** there is one more slope test, `fPLAYER_MIN_GRAB_WALL_SLOPE_NORMAL_Y`. It is the cosine of
80 *radians* (-0.110), not degrees, so it never refuses anything. The port should leave it out.

### While he holds

- `fn_8017c76c.cpp`, `GrabWall`: velocity becomes 0. He turns to face the wall and leans with its slope. He is not moved.
  His old forward direction and the flat normal are kept for the jump. Mode 82.
- Gravity 0 (`fn_8018f87c.cpp`). He does not slide.
- After **0.25 s** (`fWallGrabTime`) he falls: mode 30 (`fn_80194c30.cpp`, `WallGrabAdvance`).
- A makes the wall jump. Crouch and attack do nothing.
- After falling off, the late jump of a normal fall is not allowed (`fn_8017a524.cpp`).

### The jump

- Direction (`fn_80179a58.cpp`, `WallJumpFacing`): mirror the old forward direction f at the flat normal n:
  r = f - 2(f.n)n. He jumps **halfway between n and r**. The stick does not matter. With the 60 degree limit, this is at
  most about 30 degrees from the normal.
- Speeds (`fn_80194ca0.cpp`, `WallJumpSetup`): **12 up** and **6 forward**
  (`fWallJumpInitialYVelocity`, `fWallJumpInitialZVelocity`).
- Jump flags 0x24 (`fn_8016d960.cpp`, `JumpAdvance`):

| Flag | Meaning | Normal jump (0x0F) | Wall jump (0x24) |
|---:|---|---|---|
| 1 | Air control | yes | **no** |
| 2 | Lower jump when A is released (x 0.875 per step) | yes | **no** |
| 4 | Keeps the delay for climbable walls | yes | yes |
| 8 | (open) | yes | no |
| 32 | The stick turns him | no | **yes** |

- Steering: he turns towards the stick at **30 degrees per second** (`fTurnRateWhileJumping`). The horizontal
  velocity turns with him and keeps its size (`fn_8017a108.cpp`). If the stick points into the wall he left, the turn is
  multiplied by (1 - |stick . normal|).
- Below 5 upward, the slowing animation starts (172). At the top he tries a climbable wall, then mode 84.
- Mode 84 (`fn_801719e0.cpp`, `WallJumpFallAdvance`): same turning, no air control. The velocity follows only if
  `unknown2824` is exactly 0. A wall contact sets it to 0.05, and only air control or landing changes it. So after a
  wall jump **the body turns but the path does not** (inferred).
- In 84, A does nothing. Attack works. Crouch starts the ground pound (56) if allowed.
- Loss of air control is not used here. The settings `fAirControlLockoutTime` 2, `fAirControlFadeInTime` 1 and
  `fWallJumpUserTweakMaxDiffFromWallNormal` 45 were not seen in use.

### What this means for wall to wall jumps (inferred, by calculation)

| Start | Next grab possible | Distance at speed 6 |
|---|---|---|
| Wall jump, 12 up | about 0.25 to 0.55 s after | about 1.5 to 3.3 |
| Normal jump, 11 up | about 0.21 to 0.51 s after | depends on the speed |

The start is when he slows to 5 upward. The end is the top of the jump plus 0.12 s.

## 2. Ledges

### When he grabs

`fn_80174ca4.cpp`, `GrabLedge`. The grab ball touched an edge, and:

1. He does not move up: vertical speed <= 0.
2. The grab delay is over (`m_grabDelay`), and he is not in the stone form (power-up 2).
3. A ray from centre + (0, 0.51, 0) to the touch point is free, or hits the same surface.
4. Room below: a ball of radius 0.1 goes from his x and z at the height of the touch point **1.6 down** and hits nothing.
   (A climbable *material* does not count as a hit.)
5. He cannot stand here: a ball of radius 0.05 goes 0.9 down from the centre and hits nothing
   (`player_death_trigger.cpp`, `JinxCanStandHere`).
6. Both hands find a hold, 0.3 to each side of the touch point along the edge.

There is no test of the speed, the stick or the direction he faces.

### The hold of one hand

`enemies_wallclimber.cpp`, `Reestablish` and `TestThisPosition`:

1. Start 0.15 away from the wall and 0.1 below the hand. A ball of radius 0.1 moves 0.15 forward. It must hit the wall.
2. If not, try again turned by **+65 and -65 degrees**, with 0.6 instead of 0.15. This is how he goes round corners.
3. From the touch point, go 0.02 into the wall and 0.3 up. A ball of radius 0.1 moves 0.5 down.
4. It must hit a surface with **normal y > 0.2 and the ledge mark**. The hand is put there.

The hand's place is kept relative to the object, so moving ledges work.

### Where he is placed

- He faces the wall, at a right angle to the line between the hands (`fn_80174920.cpp`). With hands closer than 0.1 the
  direction does not change.
- Place = middle of the hands + an offset turned with him (`fn_8017416c.cpp`). z > 0 is away from the wall.
  The offset moves 10% of the way to its target in each update (`fn_801895c8.cpp`).

| State | Target offset (x, y, z) |
|---|---|
| Default (start of the grab) | (0, -0.85, 0.4) |
| Hanging, shimmying | (0, -0.5, 0.25) |
| Climbing left, right | (0, -0.5, 0.2) |
| Climbing up | (0, -0.35, 0.2) |

- Velocity becomes 0, mode 38, and the air attacks are available again.

### Hanging (38)

`player_suit_transform.cpp`, `LedgeHangAdvance`; `fn_80198c60.cpp`.

- For the first 0.25 s nothing else happens. The buttons below are handled elsewhere, so A works at once (inferred).
- Then in each step both hands are tested again: ball radius 0.1, from 0.2 above, 0.4 down, ledge mark, normal y > 0.2.
  If that fails, or he can stand here, he lets go: mode 30 with 5 backward and 5 up. (The code reads three numbers; that
  all are 5 is inferred. `input_event_bindings.cpp`.)
- He moves to his place: 0.25 back, sideways, forward again, with collisions. If blocked, he stays (`fn_801746a0.cpp`).
- After 0.3 s: hands more than 1.43 apart, or one more than 1.0 from the centre: falls, 4 backward
  (`player_climb_update.cpp`, `CheckHandsAreNotTooFarApart`).
- Touching another object: falls, 1 backward (`fn_801766c0.cpp`).

### Controls while hanging or shimmying (38, 39, 40)

| Input | Result | Where |
|---|---|---|
| Stick left or right, at least 0.5 | Shimmy: 39 left, 40 right | `LedgeHangAdvance` |
| Stick back, more than 0.5 (only in 38) | If a climbable wall is within 0.5 ahead: climbs down onto it | `LedgeHangAdvance` |
| **A** (action 0) | **Pulls up** (41) if there is room, otherwise nothing | `player_ground_pound.cpp`, `fn_8017f34c.cpp` |
| **A with the stick back**, more than 0.3 | **Drops**: 0.3 back, a little speed (0.1) back, mode 30, grab delay **0.5 s** | `fn_8017f78c.cpp` |
| Attack (action 1), after 0.75 s | The same drop | `player_claw_slash.cpp` |
| L (action 7) | Nothing | `fn_8017738c.cpp` |

**He cannot jump away from a ledge.** Action 3 (A while L is held) is only made on the ground or in mode 80
(`fn_80196814.cpp`); while hanging, A is always action 0. Action 1 has the button mask 0x2000. Which button that is was
not checked (probably B).

### Shimmying (39, 40)

`player_death_sequence.cpp` (right), `player_shadow_energy.cpp` (left), `player_heart_absorb.cpp` (both),
`enemies_wallclimber.cpp` (`fn_801EA1A4`).

- **There is no speed setting. The animation moves the hands**, and the body follows their middle.
- `player_climb_hands.cpp` takes 100 samples of each hand from the clip (bone 34 left, 21 right), times 1.1.
  Only one hand moves at a time, only in the direction of travel.
- Notes in the clip say which hand moves (`fn_80163270.cpp`, `CJinxNotificationLinkEvent`: note 1 = hand 0, note 2 =
  hand 1). Hand 0 is the left one (inferred).

| Clip | Notes (time in the clip) |
|---|---|
| Jinx_Climb-Left | 1 at 0 s, 2 at 0.467 s |
| Jinx_Climb-Right | 2 at 0 s, 1 at 0.467 s |
| Jinx_ClimbUp | 2 at 0 s, 1 at 0.233 s, 2 at 0.733 s |

  Both sideways clips play at speed 1.25 here. If the times are clip time, a hand changes after about 0.37 s (inferred).
- A hand may move if its new place is less than 1.0 from the body (or nearer than before), `Reestablish` finds a hold,
  and it stays on its own side (more than 0.05). The direction of the wall may change by less than **80 degrees**, but
  this limit is dropped if the hands were less than 0.4 apart or the hand moves towards the other.
- If not, the hand stays. So at the end of a ledge he stops and does not fall.
- Stick below 0.5: back to 38. Lost hold: lets go as in 38.

### Pulling up (41)

`fn_8016e2c8.cpp`, `fn_8016e51c.cpp`, `fn_80193fe8.cpp`.

- Room is tested with a ball of radius 0.15 (`fn_8017f34c.cpp`): from the centre 1.6 up; from 0.8 up and 0.3 forward
  another 0.8 up; from 0.9 up 0.4 forward.
- He starts at the middle of the hands, 0.7 lower. Velocity stays 0. The movement inside the clip carries him (inferred
  from `mf 7` of this mode).
- After 0.2 s, touching something solid ends it: he lets go as in 38.
- At the end of the clip: crouch (24) if L is held, otherwise stand (1).

## 3. Climbable walls (42-49), short

Not needed for the first version, so this is less detailed.

- Grab (`fn_80175754.cpp`, `GrabCliff`): delay is over, not on the ground, cannot stand here. Both hands (0.25 to each
  side) must be on the inside of a climbable face, not on its edge. Mode 49. No speed limits.
- `fn_80179684.cpp`, `AttemptCliffGrab`: looks 0.6 forward, then 0.6 forward and up, from 0.26 above the centre.
- Delay until the next grab: 0.1 s after a jump starts, 0.5 s after climbing, 1.0 s after sliding down or a leap,
  0.2 s after jumping off.
- Stick (`player_climb_hands.cpp`, `SetClimbingMode`): forward 42, left 44, right 45, back more than 0.8 slides down at
  3.7 (43), centred 46.
- A without the stick: turns round and jumps off as in a wall jump, 12 up and 6 away (`fn_80198f9c.cpp`).
  A with the stick: leap along the wall, 47, 48, 49 (`player_climb_update.cpp`, `DoClimbingLeap`).

| Leap | Sideways | Up |
|---|---:|---:|
| Up | - | 10 (the code multiplies by 1.7) |
| Diagonal | 6 | 10 |
| Left, right | 10 | 5 |
| "Up left" | 4 | 10 |

  Which setting goes with which direction was not fully checked.
- Attack: drops, 3 backward (`fn_8018f064.cpp`).
- At the top he changes to hanging if there is a ledge (`player_respawn_point.cpp`).

## 4. Animations

`play 1` means once, `scal` is the speed (both inferred from the names).

| Mode | Clip | Speed | Once |
|---|---|---:|---|
| 82 wall grab | Jinx_Wall-Grab | 1 | no |
| 83 wall jump | Jinx_Wall-Jump | 1 | yes |
| 172 slowing, 84 wall jump fall | Jinx_Fall | 1 | no |
| 50, first when he starts to hang | Jinx_Climb-Leap-UpDown-Catch | 1 | yes |
| 38 hanging | Jinx_Dangle | 1 | no |
| 39, 40 shimmy | Jinx_Climb-Left, -Right | 1.25 | no |
| 41 pull up | Jinx_PullUp | 1 | yes |
| 42 climb up | Jinx_ClimbUp | 1.25 | no |
| 43 slide down | Jinx_Climb-Slide-Down | 1 | no |
| 44, 45 climb left, right | Jinx_Climb-Left, -Right | 1.2 | no |
| 46 climb, still | Jinx_ClimbIdle | 1 | no |
| 47 leap starts (163, 166, 169) | Jinx_Climb-Leap-UpDown-Anticipate, -Left-Anticipate, -Right-Antisipation | 1 | yes |
| 48 leap (164, 167, 170) | Jinx_Climb-Leap-...-Fall | 1 | no |
| 49 catch (165, 168, 171) | Jinx_Climb-Leap-...-Catch | 1 | yes |

Blends: into the wall grab 0.0667 s (the previous mode is inferred), wall grab to wall jump 0 s, hanging to shimmying and
back 0.1667 s, between climbing modes 0.1667 s. Clip names on the disc are spelled as here, mistakes included.

## 5. What the port lacks

### Hit test (`src/collision`, `src/files/collision.*`)

| Missing | Needed for | Remark |
|---|---|---|
| Which edge was hit, or that it was the inside or a corner | Ledges | The hit test knows it and drops it |
| Direction of that edge, in the level | Hands | From the corners of the face |
| Which object was hit | Moving ledges; the "same surface" ray | |

Inner edges are already left out (`SkipsEdge`), as in the original. That is what makes "touches an edge" useful.
The build with `VEXXED_GAME_CODE` needs the same additions.
Done since: the edge and the object (`Hit::edge`, `Hit::object`), the marks of faces and materials (`Hit::kinds`), and a ball that only feels (`SolidWorld::FindTouches`).

### Movement (`src/player/vexx.*`)

The states; the grab delay; hand places; the movement inside the pull-up clip; the clips and settings above.

### Where the port does it differently on purpose

- A hand takes a hold only if it also passes the test of the next step (`Validate`). In the original, he takes it and falls.
- He does not grab a ledge if he could stand where he would hang, or if a wall or ceiling is between. In the original, he
  grabs it and lets go again after 0.25 s.
- In the first 0.25 s, he moves smoothly to where he hangs. In the original, he stays, and then goes there at once.
- When the stick changes sides quickly, he stops first. In the original, he goes on in the old direction.
- Below him, any surface counts as ground. In the original, only one with a material does. Most triangles have one.

Tried with the random player of the port on all 73 levels: about 4,400 ledges grabbed in 55 of them, 1,900 pull-ups.

## 6. Suggested order of work

1. **Hit test:** edge, object, marks and materials. Tests: a ball that falls on the rim of a box reports that edge; the
   line between two triangles of one side never does; both versions of the hit test agree; the counts of marks above.
2. **Wall grab, wall jump, fall.** Done (`Vexx::TryToGrabWall`, `TestWalls`). Needs no marks but "no wall grab" and climbable. Tests:
   - grabs at speed 2 and at 5 up or down, not at 1.9 or 5.1; not from a high jump; not at 61 degrees
   - holds 15 steps at the same height, then falls
   - jumps 12 up and 6 away; straight in gives straight out; 40 degrees in gives 20 degrees out on the other side
   - turns 30 degrees in one second; releasing A does not change the height
   - can go up between two walls about 2.5 apart; A pressed 0.2 s too early still works
3. **Grab a ledge, hang, drop, pull up.** Done (`Vexx::TryToGrabLedge`, `ledge_hands.*`, `TestLedges`). Tests: marked and unmarked box; ground less than 1.6 below the edge; still
   rising; low ceiling; stick back + A drops and does not grab again for 0.5 s.
4. **Shimmy.** Done (`Vexx::MoveHand`). Start with the hand movement from the clip. Tests: stops at the end; goes round an outer and an inner
   corner of a box; the distance after one clip is about the same in both directions.
5. **Moving ledges**, then climbable walls, then monkey bars.

## 7. Still open

- Whether a wall grab really starts before the body touches the wall. Measure it in the original.
- The speed of shimmying in the original. With its clips, the port moves about 1.2 per second.
- Whether the path really stays straight in mode 84. Easy to see in the original.
- The meaning of jump flag 8, and of the settings that the pull-up switches off (0x20 and 0x40000).
- What `fPullUpApplyNudgeTime` 0.1 does.
- The delay of the attack after a drop (`unknown808` of the settings).
- The order of the arguments for the limits when a hand looks for a climbable wall (`wall_climber.cpp`:
  85, 185, 70 and 330 degrees).
