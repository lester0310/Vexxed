# The structure of the code

A plan from 2026-12-27. Steps 0–5 are complete (`src/main.cpp` is 8 lines, `vexxed_files`/`vexxed_scene`/`vexxed_app` are enforced in CMake, `SkyPart`/`WaterPart`/`SpotsPart`/`PaintingsPart`/`HitFlashesPart`/`SmallGamePart` own their state privately, and all `main.cpp` TSV references are updated). Only opportunistic Step 6 items remain for when those files are edited anyway.

## 1. How it is now

Most of the code is in good order: 14 folders with about 43,000 lines, nearly all of it in a library that the tests use. The exception is `src/main.cpp`:

- It has 4,872 lines. The next largest file has 1,936.
- `struct Scene` (280 lines) holds everything that a running level needs. Every function can read and change all of it.
- `main()` alone has 441 lines, `UpdateCreatures` 223, `LoadReactions` 189, `LoadLevel` 179 and `DrawScene` 167.
- No test can reach it, because it belongs only to the program.
- 207 of the 442 commits since 2026-12-20 changed it, so two pieces of work at the same time nearly always meet there.

## 2. How it shall be

Two new folders, and separate CMake static libraries so the build enforces the dependency direction (`main` -> `app` -> `scene` -> subsystems -> `files`) and tests can link `app/` and `scene/` without `main()`:

```
src/main.cpp      starts the program, fewer than 100 lines
src/app/          vexxed_app: options, window, settings, menus, the loop, level changes
src/scene/        vexxed_scene: one running level; puts the parts below together
src/game, player, creatures, menu, video, audio, ...     vexxed_archive, as now
src/files         vexxed_files: reads the files of the game; uses nothing else
```

`src/scene/` gets one part for each subject. A part owns its values, and has the same few functions where they make sense: `Load`, `Update`, `Draw`.
`Scene` becomes a short list of these parts and the order in which they run. A part gets what it needs as parameters, not the whole `Scene`.

| New file | What moves there from `main.cpp` | Lines, about |
| --- | --- | --- |
| `app/options` | `Options`, `ReadOptions` | 160 |
| `app/settings_keeper` | `SaveFolder`, `SettingsKeeper`, `SystemLanguage`; the global settings become its members | 180 |
| `app/menu_part` | `MenuPart`, volumes, rumble, the camera of menus | 100 |
| `app/frame_overlay` | `DrawRate`, `DrawTimes`, `BenchmarkControls` (named to avoid colliding with `src/video/frame_times.cpp`) | 40 |
| `app/level_change` | `GoThrough`, `OpenRift`, `GoThroughRift`, the loading screen | 130 |
| `app/program` | the rest of `main()`, in functions; the events of the window | 480 |
| `scene/assets` | `LoadTexture(s)`, `LoadFilm`, `LoadModel`, `LoadFace`, `LoadEffect` | 170 |
| `scene/characters` | `AddCharacter`, `MoveCharacters` | 60 |
| `scene/creature_part` | `LoadCreatures`, `UpdateCreatures`, `PoseCreatures`, what they hold, throw and become (split during Step 3 into 2–3 files: looks, behavior, held/thrown items) | 870 |
| `scene/vexx_part` | `LoadVexx`, `MoveVexx`, `RunVexx`, his looks, wings, claws and life | 500 |
| `scene/vexx_effects` | `LoadVexxEffects`, `VexxEffectHost` | 290 |
| `scene/small_game_part` | the shadows' games | 145 |
| `scene/shadow_effects` | `ShadowEffects`: effects and sounds of the shadows | 250 |
| `scene/sky_part`, `scene/water_part` | the sky, suns and waters | 80 |
| `scene/stage_part` | bars, texts and cameras of scenes, the HUD | 140 |
| `scene/reactions_part` | `LoadReactions`, `UpdateReactions` | 215 |
| `scene/level_loader` | `LoadLevel`, `LoadSolids`, `LoadSounds` | 300 |
| `scene/draw_scene` | `DrawScene`, `DrawBehind`, `DrawLeft`, shadows, paintings | 350 |

`creature_part` is split directly into 2–3 files (looks, behavior, held/thrown items) during Step 3 so `docs/progress/functions/*.tsv` and git history only change once.

## 3. The steps

Each step is a commit of its own that changes nothing in the game. The game can be played after each one, and new work can go on between them.

0. **Safety net and guardrails.**
   - Split `src/files/*.cpp` into its own `vexxed_files` CMake static library so the build enforces the bottom layer boundary immediately (`src/files/game_disc.cpp` stays in `vexxed_disc` because it links `aurora::dvd`).
   - Add `tests/test_structure.py` (run automatically by `python3 -m unittest discover -s tests`) with:
     - a ratchet on file line counts (800 lines for new/normal files; existing larger files may only shrink),
     - include-direction checks (`files/` stays self-contained; lower layers never include `scene/` or `app/`; `scene/` never includes `app/`), and
     - validation that lowercase C++ filenames cited in `docs/progress/functions/*.tsv` exist in `src/`.
   - Add `tools/check_scenes.py` (with unit tests in `tests/test_check_scenes.py`) to capture deterministic 24-bit BMP screenshots (`--no-mods --window 640,480 --silent --screenshot ... --time ...`) across fixed scenes (main menu, first level, Dragonsreach, hub, night sky), check repeatability (`--mode repeat`), and compare against a saved baseline (`--mode record` / `--mode compare`). Pixel comparison defaults to exact match with optional `--tolerance` for per-channel rounding. Follow-up improvement: dump a short non-visual summary (Vexx position, health, shards, creature count, last sounds) alongside each capture to catch logic/audio regressions that do not change a frame.
   - No other branch has commits that wait (checked on 2026-12-27), so nothing would be in the way.
1. **The program (`app/`).** The easy part: it hardly touches `Scene`. `main.cpp` loses about 1,000 lines, and the global values are gone. Pay attention to initialization and teardown order when globals move into `SettingsKeeper` and `Program` (for example, audio closes before `aurora_shutdown()`).
2. **Loading and drawing.** `scene/scene.hpp`, `assets`, `characters`, `draw_scene`, `sky_part`, `water_part`. The functions move as they are, and `struct Scene`'s fields are grouped into sub-structs matching the target parts so `scene/scene.hpp` stays manageable and Step 5 is straightforward.
3. **The large parts.** Creature sub-parts (looks, behavior, held/thrown items), `vexx_part`, `vexx_effects`, `small_game_part`, `stage_part`, `reactions_part`: one commit for each.
4. **The rest of `main()` and `LoadLevel`.** `main.cpp` has fewer than 100 lines. Watch ownership and teardown order across level transitions (`LoadLevel`, `GoThrough`, `GoThroughRift`).
5. **Own values.** Now each part keeps its own values private, and gets the others as parameters. What does not need the graphics card moves into the
   library, with tests. Move `scene/` and `app/` into `vexxed_scene` and `vexxed_app` CMake static libraries. This is the step that makes the code better; 1 to 4 make it possible.
6. **Only when there is work on them anyway:** `level_links.cpp` (1,936 lines) and `vexx.cpp` (1,613), and the circles between folders:
   `video` uses `game` and `player`, while `player` uses `video`; `game` and `player` use each other.

With each move, `docs/progress/functions/*.tsv` must follow: 244 lines name `main.cpp` in several formats (`main.cpp (Name)`, `main.cpp: Name`, `src/main.cpp (Name)`). A small tool updates them consistently, and `tests/test_structure.py` checks that referenced source filenames exist.

### Per-step verification checklist

- `cmake --build --preset release` (warnings clean)
- `ctest --test-dir build/release --output-on-failure`
- `python3 -m unittest discover -s tests`
- `python3 tools/list_functions.py --check`
- `python3 tools/generate_dashboard.py --check`
- `python3 tools/check_scenes.py --mode compare` (against the Step 0 baseline)

## 4. Where new things go

| New thing | Place |
| --- | --- |
| A rule of the original game | `game/`, `player/` or `creatures/`, with a test; the scene part only connects it |
| Something seen or heard | `video/`, `particles/` or `audio/` |
| Something that the original did not have | A file of its own, with a setting that turns it off, and a line in [pc-port-features](pc-port-features.md) |
| A menu or a page of settings | `menu/` |
| A new system, such as Android | `app/` and `input/`; nothing below may ask which system it is |
| New maps, textures or sounds | [Mods](mods.md), not the code |

Rules, so that this does not happen again:

- `main.cpp` gets no game code.
- A file has at most about 800 lines and a function about 80. A test in `tests/` checks the files. Those that are larger now are on a list with their
  size, and may only become smaller.
- No new global values.
- Moving code and changing what it does are never in the same commit.
