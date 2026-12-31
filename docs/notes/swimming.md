# Swimming

How Vexx swims in the original, and how the port has it. File names are those of Vexx Decompiled, `src/game`. Numbers in
brackets are the modes of the original.

## 1. What is water

Not the picture of the water, but an invisible region (`region.cpp`): a box, a cylinder, a sphere or a mesh. It is water
if its `density` is more than 0 and it is turned on. A link `MergeRegion` (`link_events_part2.cpp`) adds a region to
another one or cuts it out; then only the whole counts. `FindWater` reads these from the level, and `SolidWorld` answers
whether a point is in water.

## 2. What he does

| Mode | How it begins | Port |
|---|---|---|
| surface, resting (63) | he walks in, or his head comes out of the water | `SurfaceIdle` |
| surface, swimming (64) | the swim button | `SurfaceSwim` |
| under water, resting (65) | he falls in, or his head goes under | `WaterIdle` |
| under water, swimming (66) | the swim button | `WaterSwim` |
| the same, down (67) or up (68) | the stick forward or back | `WaterSwimDown`, `WaterSwimUp` |
| leap to the shore (72) | he swims against something steep | `LeapToShore` |
| drowned (119) | no air and no health | `Drown` |

**The button** is the right trigger, which knows how far it is pressed. The port also takes `E` on the keyboard.
In the original, `B` at the surface starts a stroke, too, but its strength still comes from the trigger, so the port
leaves that out.

**At the surface** (`WaterSurfaceIdleAdvance`, `WaterSurfaceSwimAdvance`) he turns to the stick with 125 degrees per second. Each press
is a stroke, at most one in 0.6 s (`player_water_current.cpp`): strong after 0.3 s, then weaker for 2.5 s, or for 1.5 s
if the button is released. The middle of his body stays 0.25 below the surface, and he bobs by 0.08.

**Under water** (`UnderwaterIdleAdvance`, `UnderwaterSwimAdvance`) the button pushes him where he looks. The stick turns him like an
airplane: forward is down, back is up, at most 80 degrees; to the sides he turns and leans.

**Out of the water:** jump at the surface (`player_ground_pound.cpp`), crouch at the surface to dive with 80 degrees
(`player_carry_weight.cpp`), or swim to where the ground is so high that he can stand (`player_swim_drift.cpp`).
Against a wall that is at least 30 degrees towards him and has room for 2 above him, he leaps (`player_swim_paddle.cpp`):
the animation carries him about 3.7 up. If nothing is there, he falls back.

**Speed** (`actor_collision_response.cpp`): he is as heavy as the water, so he does not sink. The water slows him down by
the square of his speed. Under water he reaches about 8 per second.

**Air** (`player_cliff_climb_up.cpp`, `player_portal_check.cpp`): 32 s until the first hit, then 16, 8, 4, 2 and 1. With
six health he drowns after 63 s. The display shows the air as a bubble, see [hud](hud.md).

**Camera:** under water it stays 4 behind him, also when he goes up or down (`UseUnderwaterSwimCam` in
`JinxedCamera.cpp`). At the surface it is higher than on land, and comes up quickly if it is below him
(`WaterSurfaceIdleSetup`).

His splashes, bubbles and sounds start by themselves with the modes and animations, see [attacks.md](attacks.md).

**Currents and rising water:** regions with a current move him, see [links](links.md). The rivers #2193, #2195, #2196, #2243 and #2244 of
`world3_ext` have a current in the files but no path for it, so they push nobody, in the original either. Water takes the place of its
object (`SolidWorld::MoveWater`). Only that of `waterhead_interior` ever moves: its buttons make it rise. No link turns water on or off.

## 3. What is missing or uncertain

- **The swim suit** (216-219) and its leap out of the water (70).
- **A kick** out of the leap to the shore.
- **Swimming down looks odd:** the animation bends his back by about 100 degrees, and the body leans up to 80 degrees more.
  This follows the original: its table of modes gives 67 (down) the same update as normal swimming, and `jinx.atr` gives it
  the animation `Jinx_Swim-kick-Down`. How it looks in the running game was not checked.
- The order of push and slowing down within a step was chosen so that the speed is stable.
- Small differences on purpose: he straightens up in some steps at the surface instead of at once, and the surface is
  found more exactly, because he trembled.
- None of this was compared with the running original game yet.

## The picture under water

Regions around the water hear when the camera enters them (`types=4096`), and start the event `PostWW` in 18 levels. The rules are in `WaterWarpFullscreenEffect.cpp`
and `water_warp.cpp`, the port's in `src/game/water_warp.cpp` and `src/video/picture_effects.cpp`: the finished picture of the level is drawn again on a grid of 3 by 3
cells and multiplied by a colour. Each of the 16 points takes its part of the picture from a place that swings up to 3 % along a line, and the line turns. So that
nothing from outside of the picture is needed, 3 % are cut off at each edge. The display is drawn later and stays still.

- `rs` and `ws` are speeds, but the original uses them when it creates the effect, and the event sets them after that. So they change nothing, even where they are 100.
- The blur of the shatterspheres is an effect of the same kind, see [links.md](links.md). An effect that starts ends the others, except with `gF` 1.

Seen in the port in three levels, among them Dragonsreach and the outside of world 3, where it gets rather dark. Not compared with the running original.

## Rules from the audit of 2026-12-30, section 5

The port had these differently (`plans/audit-2026-12-30.md`). `TestWaterRules` in `tests/water_test.cpp` checks each.

- **The clock of his air** starts again with each dive (`UpdateDrowningTimersAndApplyAnyDamage`): 32 seconds, at the usual rate. So a
  link that stops it (`PauseDrowningTimer`) does so only until he dives the next time, and does nothing while he is not under water.
- **Out of the swan dive** he enters the water 80 degrees down (`UnderwaterIdleAdvance`, previous mode 92).
- **Drowned** (mode 119) he lies level and is sent down at 0.75 m/s in each step (`HandleDeath`, `DeathAdvance`). The water takes a
  little of that speed. Frozen, he floats up as before.
- **The hit of the air** is damage of kind 4: a link's protection keeps it away, and so does the time in which he is no target. The
  moment after another hit does not, because the clock ends it. The clock starts again in each case.

Still open: fire and a shock leave the swim in the original (modes 111 and 130) and not in the port; the drag of regions that are
not water; how far the leap to the shore carries.

