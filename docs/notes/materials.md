# Materials and their layers

25 December 2026. A material of the game has up to four layers: pictures, baked light, reflections and so on. The
graphics chip puts them together in steps. The numbers below come from the visible models of all levels on the disc.

| Kind | Name in the port | What it does |
|---|---|---|
| 1, 2 | `kPicture` | The usual picture. With two of them, the opacity of the vertices mixes them |
| 3 | `kLight` | Baked light |
| 4, 5 | `kMask` | Its colours say how strong the reflection after it is. It cannot be seen itself. Mostly on water |
| 6, 7, 19 | `kReflection` | A picture of the surroundings, added on top. The original treats the three alike |
| 10, 11 | `kDetail` | Fine dirt, rust or stone. It darkens what is there, and hides that big pictures are blurred |
| 15 | `kShinyPicture` | A picture whose opacity says where the next layer can be seen |
| 20, 21 | `kGlow` | Shines by itself, whatever the light. The first at half its brightness, others are added |

Of 3,437 materials, 806 have kind 10 and 775 have reflections, also Vexx's gloves.

## 1. How it works

- `src/video/material_steps.cpp` decides the steps. It needs no graphics, so `tests/material_steps_test.cpp` tests it.
  `src/video/material.cpp` gives them to the chip.
- **Order**: baked light, pictures, mask or shiny picture with its next layer, glow, reflections, details. If there are
  two pictures, the light comes at the very end, and so also falls on the reflection.
- **The place in a reflection** comes from the direction of the surface and from how the camera is turned:
  `u = 0.5 - 0.5 * (normal · right)`, `v = 0.5 - 0.5 * (normal · up)`. The position does not matter, so a flat surface has
  one colour, which changes when the camera turns.
- The original uses the direction as it is stored in the model. It does not know that an object is turned, so the
  reflection on a turning object stands still. The port does the same. It also saves work: one matrix is enough for a
  whole frame, and copies of an object can still be drawn together.
- **Opacity**: a transparent picture with an opacity below 1 uses that, and otherwise that of its vertices. The water of
  `panic_room` was too solid before.
- The climbing poles are plain in the game's files: one glowing picture of a single colour. Nothing is missing there. Only
  the pole in `piano_interior` has reflections.

## 2. Where it is in the original

| File of Vexx Decompiled | What |
|---|---|
| `render_stage.cpp`, `fn_801FD0C8` | Order of the layers, places in the pictures |
| `render_stage.cpp`, `fn_801FC4FC` | Formula of each step |
| `level_tail.cpp`, `view_orientation_matrices.cpp` | The matrix of the camera. Its first row points to the left of the picture |
| `ps2_material_and_shadow_managers.cpp`, `fn_801FF7B8` | Shows that: it changes the sign of x and z for the chip |
| `static_mesh_resource.cpp`, `enemies_world_combat_tail.cpp` | The directions of fixed models and of characters |
| `game_language_settings.cpp` | All kinds of layers are switched on at the start |

## 3. Speed

`--benchmark` in `world1/split/ac1`, three runs in turns, the middle results: 26 drawing calls before and now, and
0.24 ms before and 0.28 ms now for all work of a frame. The difference is hardly larger than that between two runs.

## 4. Uncertain or missing

- Nothing was compared with the running original yet.
- **Baked light is simpler than in the original.** There, the light of a vertex is multiplied with the lights of the level
  first (`fn_801FF44C`). Then the baked light is `picture + 2 * vertex - 1` (`lbl_802A7E64` is 1, modes 6 and 7), not
  `picture * vertex`. A trial with only the second half made everything far too bright, so both belong to the lights of
  the game, which are still missing. Until then, objects without baked light, such as the gears in
  `mechhead_interior`, are too bright, and dark rooms may be too dark. This changes the look of reflections too.
- Shadows of the game (steps 22 and 23), fog, and the waves of one special kind of water (`isShadowed`, which really
  bends the picture) are missing.
- With holes in a material, the original cuts at an opacity of 160 of 255, the port at 128.
- Some combinations that no visible model uses, such as three pictures after each other, are left out.
