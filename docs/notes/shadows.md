# Shadows

26 December 2026. Read from the code of Vexx Decompiled and from the files on the disc (GJXP51). Not compared with the
running original.

There are two kinds. Only Vexx has a shadow with his own shape. Others have a round spot, or nothing.

## 1. Vexx's shadow

- He is drawn in one grey, as his light would see him, into a picture of its own. The materials of the level then find each
  of their points in that picture, and get darker there: to 40% where the shadow is strongest.
- **Where the light is**: the middle of all lights that reach him, and the stronger ones count more. It is moved until it is at
  least 48 m away and never more than 15 degrees from straight above, so the shadow is always near his feet. If all lights are
  off, it is at (0, 100, 0) of the level. Without any lights in the level there is no shadow.
- **While he climbs a wall**, the light is 500 m behind him, so the shadow is on the wall. Mostly he hides it himself.
- **How strong it is** decides one more light of the chip, 1 m from his middle. The shadow gets weaker when the ground is more
  than about 4 m below it, and there is none on what faces away, such as ceilings.
- The chip calculates this light only at the corners of triangles. **On large triangles, whose corners are far away, the
  shadow is weak or missing**, such as at the start of `daggercrag`. This follows from the formula and is not a fault of
  the port.
- It falls on all fixed models, but not on characters, the sky and on Vexx himself.

## 2. Spots

The model `creatureshadow.mtf`, 2 cm above the ground. Settings of an object or its type:

| Setting | What |
|---|---|
| `A_SHL`, `A_SHW` | Length and width in meters. Without a width it is as wide as long. A length of 0: no spot |
| `A_SHH` | How far below the object the ground may be |
| `A_SHS` | How large the spot is at that distance; 1 is as large as directly below the object |

- About 60 levels use them, for nearly all creatures, and for some hearts, jars and platforms.
- They lie on the ground up to a slope of 45 degrees. From 13 to 15 m from the camera they disappear. Those of bosses do not.

## 3. Where it is

| Port | Original |
|---|---|
| `AimShadow` in `src/game/shadows.cpp`, with `tests/shadows_test.cpp` | `SetupShadowCamera` in `camera_behavior_follow.cpp` |
| `LevelLights::ShadowSource` | `GetPrimaryLightNearPoint` in `Light.cpp` |
| `src/video/shadow.cpp` | `CPS2ShadowManager` in `ps2_material_and_shadow_managers.cpp` |
| `AddShadow` in `src/video/material.cpp` | Steps 22 and 23 of `SetupTevStage` (a name from Vexx Decompiled) in `render_stage.cpp` |
| `SpotShadow`, `src/game/spot_shadows.cpp` | `CActor::RenderShadow` in `actor_hierarchy_behavior_suite.cpp`, `ActorShadow.cpp` |

The picture has 480 points in each direction, and the original's 240, because the port has a sharper screen. The player can choose from 240 to 1920, see [graphics-settings.md](graphics-settings.md). `GXSetScissor` only knows places up to 1705, so the largest one needs Aurora's `GXSetScissorRender`.

## 4. Speed

`--benchmark`, three runs in turns, all work of a frame in milliseconds, the middle results before and now: `ac1` 0.49 and
0.55, `daggercrag` 0.55 and 0.74, `fish_pond` 0.16 and 0.23. Other programs were busy at the time, so these are higher than
those in [lights.md](lights.md). There are 6 to 14 more drawing calls.

## 5. Not certain, or missing

- Nothing was compared with the running original.
- The original makes the picture just large enough for the box around him as his animation has it. The port takes the box at rest.
- Two private settings can hide a spot in the original. Their meaning is not known, so the port shows it whenever the object
  can be seen.
- The original does not look for the ground in the object itself. The port could find it there if the object is solid.
- Objects without a skeleton throw no shadow, which is also so in the original.
- Without `--play` there is no shadow of Vexx, because he is only one of the characters then.
