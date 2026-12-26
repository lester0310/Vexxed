# The sky and the time of day

Read from the code of Vexx Decompiled and from the files on the disc (GJXP51). Not yet compared with the real game.

## 1. The time

- Every level begins at 12:00, and its clock runs 16 times as fast as a real one: a day takes 90 minutes (`jinxed_level.cpp`).
- A link with the cause `Setup` can set another time:
  - `ChCh` with `TaCh` 28 and `App` 0 sets the part of the day: 0.65 is 15:36, at the start of a new game in the first level.
  - `tod.` with `A` 0 adds days, hours and minutes, with `A` 1 it sets those above 0.
- **Inferred:** the number 28 in the files is `kFractionOfDay`, which is 29 in `machine_parts.hpp`. `TaCh` and `App` are always one less
  there than in the code. The values, and the links of the sundials, only make sense in this way.
- `vexxed --level NAME --hour 22` shows a level at another time.

## 2. The parts of the sky

All follow the camera and are drawn first, without depth, in this order. `ACTOR_CODE` tells them apart:

| Code | What it is | Where |
|---|---|---|
| `StarField` | a ball or box with a picture | around the camera |
| `SkyColorSphere` | a ball with the colours of the day, size 195 | around the camera |
| `Sun` | a flat picture: a sun or a moon | 500 away, facing the camera |
| `Clouds` | layers of clouds, also mountains in the training level | its position in the level is that from the camera |

- **Colours** (`fn_801aa780.cpp`): the first texture has the colours of a day from left to right. It moves by the part of the day
  + 0.5. The second one, if there is one, is the stars: strength 1 from 22:00 to 4:00, 0 from 7:00 to 19:00.
- **Sun and moon** (`fn_801aac70.cpp`, `fn_801aaf68.cpp`): they go around an ellipse with the radii `SunX` and `SunZ`, tilted by `SuPi`,
  `SuYa`, `SuRo`. `SunO` is the time for one round in seconds, or 0 for one day; `SunT` is where it starts. The size is
  1000 / distance on that ellipse, so with large radii they look very small.
- `SpinX`, `SpinY`, `SpinZ` are seconds for one turn. The port uses them only for the sky so far.

## 3. Layers of materials

- **Kind 20** shines by itself (`render_stage.cpp`): the first at half its brightness, the others are added. The light does not matter.
  So the sky at noon is grey, not white. The port does this when a material has no light and no other pictures.
- **Moving textures** (`CUVModifier::Update`): 303 layers on the disc move by themselves, such as water and portals: forward, backward,
  or as a wave (there and back is only used where the movement is switched off).

## 4. Sundials

Seven worlds have one, and at certain hours something opens, such as the gate to a `sundial` level. All of it is in the links:

- When Vexx steps on the button (`sundial_top_button.atr`), it takes the controller from him, moves him to its middle, and gives him the modes `sundial_idle`,
  `sundial_turn_right` and `sundial_turn_left`. The button for jumping gives him the mode `jump` and the controller back.
- A connection adds 0.002 times the stick (input 31) to the fraction of the day (channel 29), 60 times a second: a whole day takes 8.3 seconds. Others turn the button and
  the pointer with the day.
- Tried in Dragonsreach with a script. What opens at its hour was not looked at. In Timberdale the sundial comes after the introduction of 40 seconds.

## 5. Missing

- The music is always that of the day.
- Clouds with `A_ALP` below 1 (one small game for several players) are drawn in full.
- See fog.md for the fog.
