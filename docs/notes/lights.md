# Lights

26 December 2026. Read from the code of Vexx Decompiled and from the files on the disc (GJXP51). Not compared with the
running original.

## 1. What is lit, and how

The original has three rules. `LitKind` in the port has the same.

| What | Light that is everywhere | Lights that are added |
|---|---|---|
| The level, and objects with `ISWORLD` or bit 2 in `TYPE` | `(colour * 0.38 + world) * 0.38` | Only "dynamic" ones, however far away, at full strength |
| Other objects without a skeleton | `(colour * 0.38 + object) * 0.38` | All that reach their position, `objectLights / 2` |
| Characters | the same | The same with `characterLights / 2`. They have no colours of their own, and count as white |

- The chip multiplies this sum with the colour of each vertex. It takes at most four lights.
- **Stored light** (kind 3 in [materials.md](materials.md)) then is `2 * vertex - 1 + picture * (1 - least) + least`. The
  picture is multiplied by twice that.
- **The finished picture is made 1.64 times as bright.** The original does this when it copies the picture for the
  television: the chip mixes lines with weights that normally have the sum 64, and `VIDEO_PageFlip` makes them larger by
  1.7. All of the above is made for this. Without it, everything is much too dark. The port adds the picture to itself.

## 2. The lights in the files

Objects with these kinds (`ACTOR_CODE`). They have no model.

| Kind | In levels | What |
|---|---|---|
| `Static Light Sun` | 94 | With `SUNTYPE` 1 it shines from its position, however far. With 0 only the direction counts |
| `Static Light Point` | 12 | Reaches as far as half the size of its object. At the end a 20th is left |
| `Dynamic Light Point` | 6 | The same, but it also falls on the level |
| `Dynamic Light Directional` | 3 | Falls on the level, from the direction of its position |
| `Static Light Ambient` | 88 | **Does nothing on the GameCube.** The original writes its colour to a place that nothing reads |

- `LIGHTINTENSITY` is the strength (0.5 if it is missing), `LIGHTCOLOR` the colour. If the product is above 1, the
  original makes the colour smaller and lets the light fade later instead.
- `SPECULARCOLOR`, `DISTANCE`, `RADIUS` and `STATUS` are read, but not used.
- No level has more than four lights that count, so the port leaves out the code that joins similar ones.
- **Accent lights**: the code knows them (`Vexx Camera Accent Light`), but no file on the disc has one. They are left out.

**Glowing lights** is a graphics setting (`lava-glow` in `settings.txt`, from its first name, so that saved settings stay) of the port, off by default. The original has no light from lava. Where a surface that burns (lava or fire) is close to
Vexx, one more light falls on him from there, and he takes on a warm tint (`src/video/lava_glow.cpp`). It looks for such surfaces with lines downwards around
him, so lava that falls down a wall counts only where it lands.

The same setting lets other things shine on him: his burning claws, his fireballs, lanterns, candles, fires, the lamps of the citadel, the balls of
fire that others throw, and the blue signs and doors of the hub.

- Nearly all of these are particle effects, so a table with the names of their files says which ones shine, in which colour and how far (`src/game/glow_lights.cpp`). It is
  made by hand: waterfalls and dust are drawn as brightly as fire.
- The three strongest at his place count. They come and go within 0.2 seconds. A light shines through walls, so none reaches far.
- Characters have nearly all the light that the chip can give, everywhere. More light alone could not be seen, so near such a thing the light of the level on him
  becomes up to 60 % weaker. Lava does not do this; its picture is as before.
- **The hub** has no effects for its signs. Each is an object with a dark twin (`hubdoor_powered` and `hubdoor_dead`), and the links show one of the two. A second
  table has the names of the lit ones, so a door that is still closed gives no light. The thing in the middle always shines.
- Blue light on something orange looks green, so the blue lights have more red in them than what they come from.
- `src/scene/glow_part.cpp` collects them once a frame. Vexx gets these lights, and so does each enemy or other character that stands alone. One that the game
  draws in several places at once gets none, because the copies share their light. The lava shines on Vexx only.
- **The ground, walls and objects** get light only from what moves: fireballs and their explosions, claws, balls of fire, and burning barrels. Around lanterns and
  torches the level has painted light already. The chip calculates light for the corners of triangles, and those of a level are large, so
  `src/video/shine.cpp` draws the solid parts that are near once more and adds them, with a picture of a round spot laid over them. At most six at a time. It does
  not fall on what can be seen through, such as leaves and water, it ignores which way a wall looks, and it goes through walls.
- An explosion goes out within 0.6 seconds (`GlowAges`), although its effect lasts longer.

## 3. The values of a level

`CLevelTuning` in the original, `LevelTuning` in the port. Links set them through channels. In many levels an object with a
name such as `GC Exterior Corrector` does it, so the developers made these corrections for the GameCube alone.

| Channel | `TaCh` in the files | What | At first |
|---|---|---|---|
| 49 to 51 | 48 to 50 | Colour of the light that is everywhere | white |
| 63 | 62 | Brightness of the finished picture | 1.7 |
| 64 | 63 | `least`: stored light where its picture is black | 0 |
| 65, 66 | 64, 65 | `world` and `object` | 1 and 0.5 |
| 67, 68 | 66, 67 | `characterLights` and `objectLights` | 1.5 and 1 |

- **Day and night**: `ac1`, `ac3`, `daggercrag`, `dragonsreach`, `world3_ext`, `lower_island`, `world6` and others join the
  colours to the time of day. In `world3_ext` it is violet at night. The strength of the sun follows it too.
- Dark rooms have much `least` and little `world`: `mechhead_interior` 0.56 and 0.25.
- No link changes the brightness.

## 4. Where it is

| Port | Original |
|---|---|
| `src/game/level_lights.cpp`, with `tests/level_lights_test.cpp` | `GetPointLightsNearPoint` in `Light.cpp`, `CPS2MaterialManager::BuildLights`* and `ActivateLights`* in `GC_MaterialManager.cpp` |
| `LevelTuning` | `material_params_8008459c.cpp`. The first values are from there, not from `game_language_settings.cpp` |
| `src/video/lights.cpp` | `CPS2MaterialManager::ActivateLights`* |
| `StoreLamps`, `StoreLight` in `src/video/material.cpp` | Modes 6 and 7 of `SetupTevStage`* in `render_stage.cpp` |
| `Brighten` in `src/video/picture.cpp` | `VIDEO_PageFlip` in `GC_Video.cpp` |
| Channels in `LevelLinks` | `MachineConnection.cpp` |

\* The name is from Vexx Decompiled, not from the original developers.

Models that are shown alone, without a level, get a lamp to the upper left of the camera.

## 5. Speed

`--benchmark`, three runs in turns, all work of a frame in milliseconds, the middle results before and now: `ac1` 0.29 and
0.31, `daggercrag` 0.29 and 0.26, `fish_pond` 0.13 and 0.14. That is not more than the difference between two runs. There is
one more drawing call, for the brightness.

The lights of things that shine (January 2027, three runs in turns, all work of a frame without and with them): `ac1` 0.25 and 0.26 ms, the hub 0.15 and
0.16 ms. With a fireball thrown every 0.7 seconds in `ac1` 0.39 and 0.48 ms, with 14 more drawing calls, because the ground is drawn again. This was measured on
an Apple M6 only, not on a phone. What the graphics card needs for this is prepared while the level loads; before that, the first light stopped the game for a moment.

## 6. Not certain, or missing

- Nothing was compared with the running original.
- Snow in the sun is nearly white: 4 to 8 % of the picture by day in the snow levels. The code says so, with the factor of 1.64. Pictures of the game from 2003
  show it softer, but nobody knows whether they were taken before this last step.
- The same step of the original also mixes a little of the lines above and below into each one, against flickering on old
  televisions. The port leaves this out, so its picture is sharper.
- As in the original, menus and all that is written on the screen get 1.64 times as bright too, and movies do not. The
  port does this once, at the end of the frame, so its own pages of settings are brighter as well.
- An object whose type has one more setting (`m_name228`, not known yet) also counts as part of the level. The port does not
  know that, so such an object would be lit like the others.
- Clouds that are not made to shine are lit like other objects, because their models are drawn by the same function.
