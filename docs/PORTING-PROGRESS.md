# What is ported, and what is not

This file follows the code of the original game, part by part: does the port have its own version, and what is still missing? The
[dashboard](dashboard.html) shows the milestones; this is the detailed list behind the task "Write the other parts of the game".

Checked on 2026-12-26 against Vexx Decompiled `e50440a1` and Vexxed `fdc3242`; the camera and four events were added after that.

| Mark | Meaning |
|---|---|
| ✅ | Written, and it works in the port. Small differences are in the notes |
| 🟡 | Works, but something named in the last column is missing |
| ⬜ | Not written yet |
| ➖ | Not needed: replaced by a library, or no level uses it |

**✅ does not mean "the same as the original".** Only the hit test was run against the original code
([compare_speed.py](../tools/compare_speed.py)). Everything else follows the decompiled code and the files, but nobody has compared it
with the running game yet.

## Overview

| Part | Original code | ✅ | 🟡 | ⬜ | ➖ |
|---|---:|---:|---:|---:|---:|
| [Vexx](#1-vexx) | 250 KB | 9 | 7 | 6 |  |
| [Cameras](#2-cameras) | 65 KB | 5 | 3 | 1 |  |
| [Enemies](#3-enemies) | 175 KB | 8 | 4 |  | 1 |
| [Bosses](#4-bosses) | 65 KB |  | 4 | 2 |  |
| [Links: what reacts to what](#5-links-what-reacts-to-what) | 140 KB | 1 | 3 |  |  |
| [Levels, objects and machines](#6-levels-objects-and-machines) | 325 KB | 5 | 9 | 2 |  |
| [Collision](#7-collision) | 75 KB | 1 | 3 |  |  |
| [Animation and faces](#8-animation-and-faces) | 135 KB | 3 |  | 1 |  |
| [Particles and trails](#9-particles-and-trails) | 170 KB | 2 | 1 | 1 |  |
| [Drawing](#10-drawing) | 220 KB | 3 | 5 | 1 |  |
| [Sound](#11-sound) | 110 KB | 1 | 4 |  |  |
| [Menus, display and saving](#12-menus-display-and-saving) | 130 KB | 2 | 4 | 1 |  |
| [Small games](#13-small-games) | 35 KB |  | 2 |  | 1 |
| [Movies](#14-movies) | 20 KB | 1 |  |  |  |
| [Reading the game's files](#15-reading-the-games-files) | 30 KB | 1 |  | 1 | 1 |
| [Replaced, not ported](#16-replaced-not-ported) | 440 KB |  |  |  | 3 |
| **Together** | | **42** | **49** | **16** | **6** |

"Original code" is the size of the compiled code, to show how heavy a part is. It is an estimate: about 210 KB of it belongs to functions
without a clear name, which were counted with their neighbours. It is **not** a percentage of what is done, because the port is written
anew and does not follow the original function by function.

## The largest gaps

1. **Comparing with the running original.** Nothing on this page is proven without it.
2. **Cameras of the levels:** 2 of the 20 `CameraPath` objects do nothing yet, and the small games use the usual camera.
3. **The first-person view**, on land and in water.
4. **The boss of `mummyarena`**, and the small creatures that come out of a Goo Beast.
5. **Machines and water:** the plates of the lighthouse that turn Vexx over to their other side, rods, sliding along paths, platforms that tilt, currents, water that is turned on or off.
6. **Sounds:** the music of the night, music after an introduction, and the event that changes the volume of kinds of sounds.

## 1. Vexx

`PlayerObject.cpp`, `PlayerClimb.cpp`, `PlayerAttack.cpp`, `WallClimber.cpp` → `src/player/`

| What | | Missing |
|---|---|---|
| Walking, running, sneaking, skidding, crouching | ✅ | |
| Jumps: double, high, long; falling and landing | ✅ | |
| Steep slopes | ✅ | |
| Wall grab and wall jump | ✅ | |
| Ledges | ✅ | |
| Climbing walls, nets and bars | 🟡 | The attack button does not let go |
| Poles | 🟡 | Poles that move; the attack button climbs from the top down to the side |
| Swimming, diving, air, leap to the shore | 🟡 | Currents that push him |
| Slashes, smash, uppercut, kick, dive, ground blast, stabs | 🟡 | Uppercut while running (its numbers are in no file); the size of the ground blast is a guess |
| Fire of the claws | 🟡 | The right arm does not point at the target |
| Damage, flinching, being thrown, fire, dying, lives | 🟡 | Own animations for lava, quicksand and being pressed |
| Something holds him: HobbleTrod, Sliph, Yabu | ✅ | |
| Powers: stone, wings, swimming | 🟡 | The end of slow time when the wings go |
| Small movements while he stands | ✅ | |
| Pushing doors open, using things, locks with buttons | ✅ | |
| Turning a sundial | ✅ | |
| Leaning into curves, feet on uneven ground, head that turns to things | ⬜ | `ActualLeaningRootBoneCallBack`, `FootTrackingBoneCallBack`, `HeadTrackCallBack` |
| First-person view | ⬜ | `FirstPersonAdvance`, `FirstPersonWaterAdvance` |
| Lifting, carrying and throwing things | ⬜ | Only 3 objects can be carried, all in `ac3` |
| Pressing against walls and looking around the corner | ⬜ | `GoToWallSneak`. Not checked where a player can reach it |
| Pushing against objects | ⬜ | `BeginPushing`. Not checked where it matters |
| Fly mode, a cheat | ⬜ | See [cheats](notes/cheats-and-debug-modes.md) |

Notes: [attacks](notes/attacks.md), [climbing](notes/climbing.md), [walls and ledges](notes/walls-and-ledges.md), [swimming](notes/swimming.md), [powers](notes/powers.md)

## 2. Cameras

`Camera*.cpp`, `JinxedCamera.cpp`, `BlendedCamera.cpp`, `FreeFollowCameraBehavior.cpp` → `src/video/follow_camera.*`, `src/game/camera_shots.*`

| What | | Missing |
|---|---|---|
| The camera behind Vexx, also climbing and under water | ✅ | |
| Scenes: `CameraAttractor` | ✅ | |
| `CameraCircle` | ✅ | |
| Event `Camera` | 🟡 | More things to keep in view |
| Shot of the ground blast | 🟡 | How it starts in the original was not found |
| `CameraVector`, a fixed offset | ✅ | 235 objects in 39 levels; seen in 20 places |
| `CameraPath`, along a path | 🟡 | 18 of 20 objects. The two with `Behavior` 2 (`castle_interior`, `world3_ext`) follow somebody, which is missing |
| Camera for fights (`jfeat` 1 and 2) | ✅ | On from the start; no level switches it |
| Camera of the small games (`MiniGameCameraBehavior.cpp`) | ⬜ | The port uses the usual one |

Notes: [scenes](notes/scenes.md)

## 3. Enemies

`Creature.cpp` and one file for each kind → `src/creatures/`

| What | | Missing |
|---|---|---|
| What all have in common: seeing, following, returning, being hit | 🟡 | They do not push each other; their faces do not move |
| Day and night kinds, coming back after death | ✅ | |
| Podling, Puggle, Flymbee, Hulk | ✅ | |
| Shadow Minion, Shadow Creep, Shadow Wraith | ✅ | |
| Flemblossom 1 and 2 | ✅ | |
| Krunk, Moddax, Yabu Guard | ✅ | |
| Whisper, Snicker | ✅ | |
| Flopper, Blast Bug, Boulder Dasher | ✅ | |
| HobbleTrod | 🟡 | Side branches of its lightning |
| Sliph, Shark, Rex | 🟡 | The neck or head does not turn to Vexx |
| Goo Beast | 🟡 | The small ones that come out of it (`MiniGooBeast`) |
| Generator, Shrieker | ✅ | Creatures that come out of nowhere, in 7 levels. The snowballs of the igloo fall, but Vexx cannot touch or carry them |
| Flink, Snuffle, TikTok | ➖ | The code is there, but no level has one |

Notes: [creatures](notes/creatures.md), [generators](notes/generators.md)

## 4. Bosses

`Sumo.cpp`, `Yabu.cpp`, `Mummy.cpp` → `src/creatures/creature_{sumo,yabu,monster,last_yabu}.cpp`

| What | | Missing |
|---|---|---|
| Sumo | 🟡 | Nobody has won the fourth round fairly |
| Yabu, first form, and his wraiths | 🟡 | The spider legs at the end; not won fairly |
| Yabu, the monster | 🟡 | The turning head, the shadow where it comes down; not won fairly |
| Yabu, last form | 🟡 | Not won fairly |
| Mummy (`Bosses: Mummy`, `MummyBall`) | ⬜ | One, in `mummyarena` |
| `Bosses: Sumo1` | ⬜ | One object in `ac1`. Not known whether it ever appears |

## 5. Links: what reacts to what

`Link*.cpp`, `PredefinedLink*.cpp`, `GameEvents.cpp` → `src/files/links.*`, `src/game/link_runner.*`, `src/game/level_links.*`

| What | | Missing |
|---|---|---|
| Reading and running links, with delays and repeats | ✅ | |
| Causes: 39 of 42 kinds | 🟡 | `Contr` (2 uses), `Sound` (5), `Tod` (1) |
| Conditions: 8 of 10 kinds | 🟡 | `lc_level` (4), `lc_vsc` (3) |
| Events: 73 of 85 kinds | 🟡 | The 12 kinds below, together 118 of 44,538 uses |

"Kinds" are those on the disc that the GameCube game knows. A kind counts as soon as the port does something with it; some do not have
every setting yet, see [links](notes/links.md).

| Event without code | Uses | What it does |
|---|---:|---|
| `ParR` | 42 | Ends the effects of an object |
| `jnote` | 32 | Sets one of four marks of Vexx |
| `Snd` | 20 | Volume of kinds of sounds |
| `jlvl` | 6 | Not known yet |
| `jimpulse` | 4 | Pushes the source forward |
| `jtimer` | 4 | The time under water |
| `Mat` | 4 | Changes a material |
| `jacl` | 2 | Vexx cannot be steered in the air |
| `jcmd`, `jlspawn`, `PlayPG`, `Shadow` | 1 each | Walk to a place, make an object on the next visit, play a performance, limits of shadows |

`MorphExpr` works for animations and when a level starts it for Vexx. No level does it for another object. `PostSH` draws nothing in the original for the GameCube.

## 6. Levels, objects and machines

`Actor*.cpp`, `JinxedLevel.cpp`, `Path*.cpp`, `MachineConnection.cpp`, `PlatformBehaviour.cpp`, `Region.cpp` → `src/files/level.*`, `src/game/`

| What | | Missing |
|---|---|---|
| Objects, types and what they stand on | ✅ | |
| Going from level to level, saved values | 🟡 | A level always starts anew; the original can keep it in memory as it was |
| Regions: box, ball, cylinder | ✅ | |
| `ComplexRegion` | 🟡 | 3 objects. Its real shape counts only for water |
| Paths | 🟡 | Sliding along a path (`SlidesOnPath`) |
| Machines that drive each other | 🟡 | Rods, fixing at hot points (17 links), channels for sounds, lights, fog and the stick |
| Platforms that sink or fall | 🟡 | Platforms that tilt; ones that push Vexx from the side or from below |
| Hanging bridges | ✅ | |
| Pillows, drums, conveyor belts, steam | 🟡 | The same settings in the collision files |
| Pickups: hearts, shards, soul jars, health, lives | 🟡 | The extra life and the heart for 100 shards were not seen yet |
| Things that hurt: fire, spikes, presses, depth | 🟡 | Fire and creatures do not damage objects |
| Time of day and sundials | ✅ | |
| Hall of Heroes and the choice of a heart | 🟡 | The end with 60 hearts was not tried |
| `ProximityMonitor`, `LineMonitor` | ✅ | 85 objects in 53 levels, 14 in 7. The ring around Sumo's head, which three of them move, was not seen |
| `WindShip` | ⬜ | One, in `world6` |
| `Synchronized`, `CinemaDarby` | ⬜ | 3 objects that wait for sounds in the scenes with Darby. Not checked what is lost without them |

Notes: [links](notes/links.md), [hub](notes/hub.md), [scenes](notes/scenes.md)

## 7. Collision

`Collision*.cpp`, `Intersection.cpp` → `src/collision/`, `src/files/collision.*`

| What | | Missing |
|---|---|---|
| Hit test with models | ✅ | Compared with the original code: same results |
| Objects whose shape is a ball, box or cylinder and not a model | 🟡 | Only pickups, targets, creatures and regions have one. Not checked which solid objects need it |
| Levels with moving objects | 🟡 | Objects that only links move go through walls, such as schools of fish |
| Water regions | 🟡 | Water that is turned on or off while playing |

## 8. Animation and faces

`Anim*.cpp`, `Morph*.cpp`, `DynamicMesh*.cpp`, `Performance.cpp` → `src/animation/`, `src/files/{animation,character,expression}.*`

| What | | Missing |
|---|---|---|
| Skeletons, animations, smooth changes | ✅ | |
| Hands that hold on to things | ✅ | |
| Faces and blinking | ✅ | |
| Performances (`PlayPG`) | ⬜ | Used once on the disc |

Notes: [facial expressions](notes/facial-expressions.md)

## 9. Particles and trails

`Particle*.cpp`, `Emit*.cpp`, `Swoosh*.cpp`, `LightningBolt.cpp` → `src/particles/`, `src/video/particle_effects.*`

| What | | Missing |
|---|---|---|
| Particle effects and their formulas | ✅ | |
| Trails | ✅ | |
| Lightning | 🟡 | Side branches |
| Ending the effects of an object (`ParR`) | ⬜ | 42 uses |

Notes: [particles](notes/particles.md)

## 10. Drawing

`render_stage.cpp`, `Material*.cpp`, `Light.cpp`, `Fog.cpp`, `Shadow*.cpp`, `Portal.cpp`, `*FullscreenEffect*.cpp` → `src/video/`

| What | | Missing |
|---|---|---|
| Models, textures, moving textures, reflections | ✅ | |
| Water that bends the picture (`isShadowed`) | ⬜ | |
| Lights | 🟡 | Menus and texts are not as bright as in the original |
| Fog | 🟡 | Fog seen through rifts |
| Shadows | ✅ | |
| Sky, sun, stars, clouds | 🟡 | Clouds that are partly transparent |
| Rifts to other worlds, live paintings | 🟡 | Rifts to another place in the same level |
| Shaking, flashes, blur, traces, picture under water | ✅ | |
| Objects that fade out | 🟡 | Vexx disappears at once in scenes |

Notes: [materials](notes/materials.md), [lights](notes/lights.md), [fog](notes/fog.md), [shadows](notes/shadows.md), [sky](notes/sky.md)

## 11. Sound

`audio_*.cpp`, `AudioInstance.cpp`, `Sound*.cpp` → `src/audio/`

| What | | Missing |
|---|---|---|
| Mixer, distance and side, mono and stereo | ✅ | "Surround" sounds like stereo |
| Sounds of Vexx and of objects | 🟡 | Changes of pitch and side while a sound plays |
| Sounds of enemies | 🟡 | Those that the code plays, not the links |
| Music | 🟡 | The music of the night; music after an introduction |
| Volumes | 🟡 | The volume in the options was not checked against the original; event `Snd` |

Notes: [sound](notes/sound.md)

## 12. Menus, display and saving

`Widget.cpp`, `HUD.cpp`, `GameHUD.cpp`, `VexxTextMessage.cpp`, `MascotSavedGame.cpp` → `src/menu/`

| What | | Missing |
|---|---|---|
| Title, main menu, options, pause menu | ✅ | |
| Inventory | 🟡 | The diary of Reia was not looked at |
| Texts in levels, five languages | ✅ | |
| Health, air, lives, hearts, power, countdowns | 🟡 | The counters do not leave for a moment (`jhud` 4) |
| Saving and loading | 🟡 | The played time; saved games of the original memory card |
| Vibration of the controller | 🟡 | From creatures and particles; nobody has felt it yet |
| Warning when a controller is unplugged | ⬜ | `CheckForAndHandleControllersBeingUnplugged` |

Notes: [menus](notes/menus.md), [display](notes/hud.md)

## 13. Small games

`Referee.cpp`, `FallAwayGame*.cpp`, `RingsGame*.cpp` → `src/game/{mini_game,tile_game,ring_game}.*`

| What | | Missing |
|---|---|---|
| Falling tiles (worlds 2 and 5) | 🟡 | The hard one was not won yet |
| Rings (worlds 1 and 4) | 🟡 | The hard one was not won yet |
| The fight in world 6 | ➖ | A leftover of the original, without rules or a way to it |

Notes: [small games](notes/minigames.md)

## 14. Movies

`thp_player.cpp`, `ps2_streaming_video.cpp` → `src/movies/`

| What | | Missing |
|---|---|---|
| Five movies with sound, in five languages | ✅ | |

Notes: [movies](notes/movies.md)

## 15. Reading the game's files

`tree_file.cpp`, `TextFile.cpp`, `CompiledTextPart.cpp` → `src/files/`

| What | | Missing |
|---|---|---|
| Archives, texts, textures, fonts, models, sounds | ✅ | |
| Choosing the disc image in a window, and taking the files out of it | ⬜ | Today it is given on the command line |
| Lists that load files in advance (`PreCacheManager`) | ➖ | The port loads a level at once |

## 16. Replaced, not ported

| What | | Instead |
|---|---|---|
| Nintendo's libraries (`sdk_*`): graphics, pads, disc, memory card | ➖ | Aurora and SDL |
| Memory, lists, texts (`x_*`, `crt_*`) | ➖ | Standard C++ |
| Drivers for the GameCube (`GC_*`) | ➖ | Aurora, SDL and files of the port |

## How to keep this up to date

1. When a part is finished, change its mark, and empty or shorten the last column.
2. Run `python3 tools/count_progress.py`. It counts the marks and writes the overview again.
3. If a milestone changes too, edit [`tasks.toml`](progress/tasks.toml) as well.
