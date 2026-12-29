# Fog

26 December 2026. Read from the code of Vexx Decompiled and from the files on the disc (GJXP51). Not compared with the
running original.

## 1. How it works

- The object of the kind `Deity` holds the fog, in the settings of its type and then in its own:

  | Setting | What | Without it |
  |---|---|---|
  | `F_F` | Bits. Without the first one there is no fog | 0 |
  | `F_T` | How thick it is, from 0 to 1 | 1 |
  | `F_BD`, `F_ED` | Where it begins and ends, in meters | 0 and 100 |
  | `F_C` | Colour. Red is the lowest byte | white |

- 50 levels set some of these, and 32 of them switch the fog on.
- **It is linear**: `(distance - start) / (end - start)`. The graphics chip can do more kinds, but the game always asks for
  this one.
- **The end is not that of the files.** For thin fog, the original moves the end away, and does so twice. Then it also
  loses the start from the sum: `end = ((F_ED - F_BD) / F_T) / F_T`. With `F_T` 1 it is `F_ED - F_BD`. So the fog of
  `monestary` ends at 278 m and not at 75 m. The port does the same.
- **What has no fog**: the stars, the coloured sky and the sun. Clouds, mountains and all else have it.
- **Particles that shine or darken** are mixed with black instead of the colour of the fog, so they fade away. Trails, such as
  those of the claws, always are.

## 2. How it changes

- **With the time of day**: links with the event `CoCh` join the time to red, green and blue. In `ac1`, `ac3`, `daggercrag`,
  `dragonsreach`, `waterhead_interior` and `world3_ext` the fog is nearly black at night. `daggercrag` has two objects that
  both do it; the last one counts.
- **Under water** (`ChCh` when Vexx enters or leaves a region): thicker and nearer in `ac1`, `ac3`, `world3_ext`,
  `waterhead_interior` and `fish_pond`. It changes at once.
- The channels are `TaCh` 31 to 37 in the files, one less than in the code: thickness, start, end, red, green, blue, grey.
- The event `Fog`, which would change it slowly, is in no level. The port leaves it out.

## 3. Where it is

| Port | Original |
|---|---|
| `src/game/level_fog.cpp`, with `tests/level_fog_test.cpp` | `Fog.cpp`, `CPS2FogManager::SetRange` in `ps2_fog_manager.cpp` |
| `src/video/fog.cpp` | `ENG_ApplyFog`* in `engine_states.cpp`, the table of kinds in `snapshot_effect.cpp` |
| `LevelLinks::SetChannel` | `MachineConnection.cpp` |
| Who has fog: `DrawScene` in `src/app/draw_frame.cpp`, `DrawBackdrops` in `src/video/model.cpp` | `CLevel::RenderFirstActorsWithoutFog`* in `Level.cpp`, `quad_renderer.cpp`, `SwooshRender.cpp` |

\* The name is from Vexx Decompiled, not from the original developers.

## 4. Not certain, or missing

- Nothing was compared with the running original.
- That clouds have fog is inferred: their place in the order of drawing is 9, and the original switches the fog on after 4.
  The function with this 9 has no name yet; its place in the file fits the clouds.
- Fog that is seen through portals to other levels is missing, like these portals.
