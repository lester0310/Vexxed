# What is ported, and what is not

The [function list](FUNCTIONS.md) tracks implementation. This page covers what players can do, remaining differences and checks that still need a playthrough.
See the [dashboard](dashboard.html) for milestones and the [release checklist](notes/next-steps.md) for package checks.

**The base is the finished decompilation**, Vexx Decompiled `690cd911` of 2026-12-26: all 10,716 functions are the same as in the GameCube game, and all
of its data comes from the source. The port uses its own C++ implementations and replacements.

Checked on 2026-12-26 by reading both projects and the links of the levels, against `dbb92e8f`; the marks were brought up to date with Vexxed `4526836`. The 33
commits after `dbb92e8f` changed no behaviour that is known: they joined files and made the last functions exact. The files that were read only in small parts then were read for the list of functions, which has the details. On 2026-12-28 the rows for what had been added since then were checked against the code.

| Mark | Meaning |
|---|---|
| ✅ | Written, and it works in the port. Small differences are in the notes |
| 🟡 | A known difference or a gameplay check remains |
| ⬜ | Not written yet |
| ➖ | Not needed: replaced by a library, or no level uses it |

**✅ does not mean "the same as the original".** Only the hit test was run against the original code
([compare_speed.py](../tools/compare_speed.py)). Everything else follows the decompiled code and the files, but nobody has compared it
with the running game yet.

## What remains for testing

- On 2026-12-29, all 74 levels with a player start ran for 60 frames on macOS with the European GameCube disc. Scripted input has completed the first level. A continuous playthrough to the credits is still open.
- Some boss fights required assistance in tests. The [heart tracker](notes/hearts.md) lists routes that still need to be played, including the crate in Podling Garden and the rotating plates in Daggercrag.
- The maintainer has tested Vexxed on Windows, Linux (Ubuntu 26.10, AppImage), macOS (Apple silicon) and Android.
- The [Android version](notes/android.md#not-tried-yet) has run on one phone model so far.
- Check saves, controller vibration and reconnection on each platform.
- Compare the game side by side with the original. The [release checklist](notes/next-steps.md) distinguishes these checks from repeatable screenshots.

## 1. Vexx

`PlayerObject.cpp`, `PlayerClimb.cpp`, `PlayerAttack.cpp`, `WallClimber.cpp` → `src/player/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Walking, running, sneaking, skidding, crouching | ✅ | |
| Jumps: double, high, long; falling and landing | ✅ | Long falls hurt, a run into a wall throws him back, and he can jump out of a hard landing |
| Steep slopes | ✅ | |
| Wall grab and wall jump | ✅ | |
| Ledges | 🟡 | The attack button does not let go |
| Climbing walls, nets and bars | 🟡 | The attack button does not let go |
| Poles | ✅ | Also those that move (six levels) or are switched (two levels): he rides along, and falls when one is gone |
| Swimming, diving, air, leap to the shore | ✅ | |
| Slashes, smash, uppercut, kick, dive, ground blast, stabs | ✅ | Each blow is where the original has it, and stays for a moment. Walls and guards push him back |
| Fire of the claws | ✅ | |
| Damage, flinching, being thrown, fire, dying, lives | ✅ | Separate death animations for lava, quicksand and crushing |
| Something holds him: HobbleTrod, Sliph, Yabu | ✅ | |
| Powers: stone, wings, swimming | ✅ | Losing the wings ends slow time |
| Small movements while he stands | ✅ | |
| Pushing doors open, using things, locks with buttons | ✅ | |
| Turning a sundial | ✅ | |
| Leaning into curves, feet on uneven ground, head that turns to things | ✅ | |
| First-person view | ✅ | Look around on land, on bars or at the water surface with `Z` or controller `X` |
| Lifting, carrying and throwing things | ✅ | Seen with a stone head in `ac3`. The snowballs in `igloo_inside` have the same setting, but were not tried |
| Pressing his back against a wall | ✅ | He moves along it and looks around its corner |
| Pushing against objects | 🟡 | A crate in `podling_garden` moves by its links. In the original it also gets his own speed; compare that, and how he turns while he pushes, with a console |
| Sitting at a machine (`beast_...`, `breakout_lean_...`) | ✅ | The cannon of `world6` fires, and the stick in `castle_interior` moves the paddle of Breakout |
| Fly mode, a cheat | ✅ | With wings, which the original does not show. See [cheats](notes/cheats-and-debug-modes.md) |

Notes: [attacks](notes/attacks.md), [climbing](notes/climbing.md), [walls and ledges](notes/walls-and-ledges.md), [swimming](notes/swimming.md), [powers](notes/powers.md), [body](notes/posture.md)

## 2. Cameras

`Camera*.cpp`, `JinxedCamera.cpp`, `BlendedCamera.cpp`, `FreeFollowCameraBehavior.cpp` → `src/video/follow_camera.*`, `src/game/camera_shots.*`

| What | Status | Notes and remaining checks |
|---|---|---|
| The camera behind Vexx, also climbing and under water | ✅ | Spring eye & look-at smoothing, wall sliding, terrain-avoidance cone apex, portal approach/reversal |
| Scenes: `CameraAttractor` | ✅ | |
| `CameraCircle` | ✅ | |
| Event `Camera` | ✅ | Keep/release (single and `ReleaseAll`), distances, heights, stand, behind, roll, FOV |
| Shot of the ground blast | ✅ | |
| `CameraVector`, a fixed offset | ✅ | 235 objects in 39 levels; slides along blocking walls when `camcollisionwhileactive` is set |
| `CameraPath`, along a path | ✅ | All 20. One slides along its path beside Vexx (`Behavior` 2, the cage in `world3_ext`) |
| Camera for fights (`jfeat` 1 and 2) | ✅ | On from the start; no level switches it |
| Camera of the small games (`MiniGameCameraBehavior.cpp`) | ➖ | Never seen: in all four small games the level's own cameras are always active |

Notes: [scenes](notes/scenes.md)

## 3. Enemies

`Creature.cpp` and one file for each kind → `src/creatures/`

| What | Status | Notes and remaining checks |
|---|---|---|
| What all have in common: seeing, following, returning, being hit | 🟡 | Check Fuegore damage. The disc has no creature facial expressions. |
| Day and night kinds, coming back after death | ✅ | |
| Podling, Puggle, Flymbee, Hulk | ✅ | |
| Shadow Minion, Shadow Creep, Shadow Wraith | ✅ | |
| Flemblossom 1 and 2 | ✅ | |
| Krunk, Moddax, Yabu Guard | ✅ | |
| Whisper, Snicker | ✅ | |
| Flopper, Blast Bug, Boulder Dasher | ✅ | |
| HobbleTrod | ✅ | Lightning supports side branches |
| Sliph | ✅ | |
| Shark, Rex | ✅ | |
| Goo Beast, with its small ones | ✅ | |
| Generator, Shrieker | ✅ | Creatures that come out of nowhere, in 7 levels. The snowballs of the igloo fall, and Vexx can carry them, see [Vexx](#1-vexx) |
| Flink, Snuffle, TikTok | ➖ | The code is there, but no level has one |

Notes: [creatures](notes/creatures.md), [generators](notes/generators.md)

## 4. Bosses

`Sumo.cpp`, `Yabu.cpp`, `Mummy.cpp` → `src/creatures/creature_{sumo,first_sumo,mummy,yabu,monster,last_yabu}.cpp`

| What | Status | Notes and remaining checks |
|---|---|---|
| World 4 Sumo (`Bosses: Sumo2`) | 🟡 | The fourth round still needs an unassisted win |
| Yabu, first form, and his wraiths | 🟡 | The spider legs at the end; not won fairly |
| Yabu, the monster | 🟡 | The head tracks Vexx. Check the landing shadow and win without assistance. |
| Yabu, last form | 🟡 | Not won fairly |
| Mummy (`Bosses: Mummy`, `MummyBall`) | 🟡 | One, in `mummyarena`, needed for a heart. The heart appears after the fight. Nobody has won it fairly: for the test the ball did not touch Vexx, and he was put beside the resting Mummy |
| World 1 Sumo (`Bosses: Sumo1`) | ✅ | The maintainer won all three rounds in Timberdale (`ac1`) without assistance. The Sumo's tackle knocks Vexx back without costing health. |

## 5. Links: what reacts to what

`Link*.cpp`, `PredefinedLink*.cpp`, `GameEvents.cpp` → `src/files/links.*`, `src/game/link_runner.*`, `src/game/level_links.*`

| What | Status | Notes and remaining checks |
|---|---|---|
| Reading and running links, with delays and repeats | 🟡 | `Entered` and `Exited` also come from other objects, `Collided` from Vexx, claw fire and what flies or rolls. Objects that only links or paths move do not collide |
| Causes: 41 of 42 kinds | 🟡 | `Contr` (2 uses). Nobody sends the values of `Level.` for portals and for levels in front |
| Conditions: 10 kinds | ✅ | |
| Events: 81 of 85 kinds | 🟡 | `jimpulse`, `Mat`, `Shadow` and `PostSH`, together 12 of 44,538 uses. The links of `admin` do not run. `Damage` does not reach creatures |

"Kinds" are those on the disc that the GameCube game knows. A kind counts as soon as the port does something with it; some do not have
every setting yet, see [links](notes/links.md).

| Event without code | Uses | What it does |
|---|---:|---|
| `jimpulse` | 4 | Pushes the source forward |
| `Mat` | 4 | Nothing to do: shows a material of Podlings that already shows |
| `Shadow` | 1 | Limits of shadows |

`MorphExpr` works for animations and when a level starts it for Vexx. No level does it for another object. `PostSH` draws nothing in the original for the GameCube.

## 6. Levels, objects and machines

`Actor*.cpp`, `JinxedLevel.cpp`, `Path*.cpp`, `MachineConnection.cpp`, `PlatformBehaviour.cpp`, `Region.cpp` → `src/files/level.*`, `src/game/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Objects, types and what they stand on | ✅ | |
| Going from level to level, saved values | 🟡 | A level always starts anew; the original can keep it in memory as it was, also below one that opens on top of it. The ways through the towers and the Escher cubes were not tried |
| Regions: box, ball, cylinder | 🟡 | Wind, updrafts and currents push Vexx (192 regions in 22 levels), but not creatures and loose objects. Regions do not hurt creatures |
| Loose objects: speed, bouncing, rolling | 🟡 | The football, cannon balls, boulders and pieces move. The ball of the Breakout game comes back from walls, paddle and blocks. Missing: objects that push each other |
| `ComplexRegion` | 🟡 | 3 objects. Its real shape counts only for water |
| Paths | ✅ | |
| Machines that drive each other | 🟡 | Channels for sounds, and things that carry Vexx without being his ground |
| Platforms that sink, fall, tilt or roll | 🟡 | Turning one by running against its side; other weights than Vexx |
| Hanging bridges | ✅ | |
| Pillows, drums, conveyor belts, steam | 🟡 | The same settings in the collision files |
| Pickups: hearts, shards, soul jars, health, lives | ✅ | |
| Things that hurt: fire, spikes, presses, depth | 🟡 | Fire and creatures do not damage objects |
| Time of day and sundials | ✅ | |
| Hall of Heroes and the choice of a heart | ✅ | All nine world doors and the 60-heart portal to the Shadow Realm were tested separately |
| `ProximityMonitor`, `LineMonitor` | ✅ | 85 objects in 53 levels, 14 in 7. The ring around Sumo's head, which three of them move, was not seen |
| `WindShip` | ✅ | One, in `world6`: it flies faster while Vexx holds a button at its cannon |
| `Synchronized`, `CinemaDarby` | ✅ | Darby's head speaks beside his messages. His gestures begin at once, not when the speech has begun to stream |

Notes: [links](notes/links.md), [hub](notes/hub.md), [scenes](notes/scenes.md)

## 7. Collision

`Collision*.cpp`, `Intersection.cpp` → `src/collision/`, `src/files/collision.*`

| What | Status | Notes and remaining checks |
|---|---|---|
| Hit test with models | ✅ | Compared with the original code: same results |
| Objects whose shape is a ball or a box and not a model | ✅ | Compared with the original code: same results. Shapes on bones move with them, but do not carry him |
| Levels with moving objects | 🟡 | Objects that only links move go through walls, such as schools of fish |
| Water regions | ✅ | Its water rises in `waterhead_interior`, the only place where water moves |

## 8. Animation and faces

`Anim*.cpp`, `Morph*.cpp`, `DynamicMesh*.cpp`, `Performance.cpp` → `src/animation/`, `src/files/{animation,character,expression}.*`

| What | Status | Notes and remaining checks |
|---|---|---|
| Skeletons, animations, smooth changes | ✅ | |
| Hands that hold on to things | ✅ | |
| Faces and blinking | ✅ | |
| Performances (`PlayPG`) | ✅ | Used once on the disc: Vexx runs out of the Hall of Heroes when he sees Timberdale for the first time |

Notes: [facial expressions](notes/facial-expressions.md)

## 9. Particles and trails

`Particle*.cpp`, `Emit*.cpp`, `Swoosh*.cpp`, `LightningBolt.cpp` → `src/particles/`, `src/video/particle_effects.*`

| What | Status | Notes and remaining checks |
|---|---|---|
| Particle effects and their formulas | 🟡 | Particles without physics do not hit anything |
| Links of particles: hitting the ground, dust, splashes, sounds | ✅ | 39 particles have them |
| Trails | ✅ | |
| Lightning | ✅ | Includes side branches when the effect requests them |
| Ending the effects of an object (`ParR`) | ✅ | 42 uses, most of them lamps that change with the hour |

Notes: [particles](notes/particles.md)

## 10. Drawing

`render_stage.cpp`, `Material*.cpp`, `Light.cpp`, `Fog.cpp`, `Shadow*.cpp`, `Portal.cpp`, `*FullscreenEffect*.cpp` → `src/video/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Models, textures, moving textures, reflections | ✅ | |
| Waves on water (code `Water`) | ✅ | 5 surfaces in 4 levels: `hallofheroes`, `waterhead_interior`, `inside_leviathan`, `training_level`. |
| Water that bends the picture (`isShadowed`) | ⬜ | |
| Lights | ✅ | Menus and texts are brightened as in the original's code; not compared by eye |
| Fog | ✅ | Also behind rifts and in live paintings |
| Shadows | ✅ | |
| Sky, sun, stars, clouds | 🟡 | Clouds that are partly transparent |
| Rifts to other worlds, live paintings | ✅ | Rifts within a level can also move Vexx to a named exit |
| Shaking, flashes, blur, traces, picture under water | ✅ | |
| Objects that fade out | 🟡 | Vexx disappears at once in scenes |

Notes: [materials](notes/materials.md), [lights](notes/lights.md), [fog](notes/fog.md), [shadows](notes/shadows.md), [sky](notes/sky.md)

## 11. Sound

`audio_*.cpp`, `AudioInstance.cpp`, `Sound*.cpp` → `src/audio/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Mixer, distance and side, mono and stereo | ✅ | "Surround" sounds like stereo |
| Sounds of Vexx and of objects | ✅ | Muffled sound under water, ground material modifiers, pause/resume in place, and smooth volume, pitch and balance changes while playing |
| Sounds of enemies | ✅ | The links play them; no call that plays a sound was found in the original's creature code |
| Music | ✅ | Day and night music crossfade with the time of day, plus link-triggered music for fights, races and victories |
| Volumes | ✅ | Options volumes and `Snd` events |

Notes: [sound](notes/sound.md)

## 12. Menus, display and saving

`Widget.cpp`, `HUD.cpp`, `GameHUD.cpp`, `VexxTextMessage.cpp`, `MascotSavedGame.cpp` → `src/menu/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Title, main menu, options, pause menu | ✅ | "Extras" is left out: it is an advertisement for another game, and its film is not on the European disc |
| Languages, graphics settings | ✅ | The port's own "Settings" screen, with the tab "Graphics", see [graphics settings](notes/graphics-settings.md) |
| Inventory | ✅ | Includes Reia’s diary, locked and unlocked entries, navigation and text/listen prompts |
| Texts in levels, five languages | ✅ | |
| Health, air, lives, hearts, power, countdowns | 🟡 | Lives are not hidden while a text waits |
| Saving and loading | 🟡 | Four slots, played time and the save menu after a heart work. The GameCube save reader is only called by a unit test. |
| Vibration of the controller | 🟡 | From creatures and particles; nobody has felt it yet |
| Warning when a controller is unplugged | ✅ | Pauses and shows a banner in five languages; not tried with a real controller |

Notes: [menus](notes/menus.md), [display](notes/hud.md)

## 13. Small games

`Referee.cpp`, `FallAwayGame*.cpp`, `RingsGame*.cpp` → `src/game/{mini_game,tile_game,ring_game}.*`

| What | Status | Notes and remaining checks |
|---|---|---|
| Falling tiles (worlds 2 and 5) | 🟡 | Three-round wins and the heart award pass in tests. Win the hard game in normal play. |
| Rings (worlds 1 and 4) | 🟡 | Three-round wins and the heart award pass in tests. Win the hard game in normal play. |
| The fight in world 6 | ➖ | A leftover of the original, without rules or a way to it |

Notes: [small games](notes/minigames.md)

## 14. Movies

`thp_player.cpp`, `ps2_streaming_video.cpp` → `src/movies/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Five movies with sound, in five languages | ✅ | |
| The movies of PlayStation 2 and Xbox discs | ✅ | Decoded from start to end with [FFmpeg](notes/ffmpeg.md). The Windows workflow skips it. |

Notes: [movies](notes/movies.md)

## 15. Reading the game's files

`tree_file.cpp`, `TextFile.cpp`, `CompiledTextPart.cpp` → `src/files/`

| What | Status | Notes and remaining checks |
|---|---|---|
| Archives, texts, textures, fonts, models, sounds | ✅ | |
| Choosing the disc image in a window, and taking the files out of it | ✅ | Setup and Change Disc support [these images](notes/discs.md). A command-line path bypasses setup. |
| Lists that load files in advance (`PreCacheManager`) | ➖ | The port loads a level at once |

## 16. Replaced, not ported

| What | | Instead |
|---|---|---|
| Nintendo's libraries (`sdk_*`): graphics, pads, disc, memory card | ➖ | Aurora and SDL |
| Memory, lists, texts (`x_*`, `crt_*`) | ➖ | Standard C++ |
| Drivers for the GameCube (`GC_*`) | ➖ | Aurora, SDL and files of the port |

## Reported bugs

Found by playing the port.

| Reported | What | |
|---|---|---|
| 2026-12-26 | Vexx was missing in the main menu | ✔ |
| 2026-12-26 | "Extras" could not be selected | ✔ Left out, see [menus](notes/menus.md) |
| 2026-12-26 | No way to choose the language | ✔ |
| 2026-12-26 | Only 4:3, and no page for enhancements in the options | ✔ The page is called "Graphics" |
| 2026-12-26 | Blows were measured from the hand of Vexx and not from himself, and so most were in the wrong place | ✔ The fights with bosses were not tried again since then |
| 2026-12-26 | A hit pushed Vexx out of the rock while he became the lava one | ✔ |
| 2026-12-26 | White light near the portal in Timberdale | ✔ The glow of the sun stood there, see [sky](notes/sky.md) |
| 2026-12-26 | Vexx did not throw the power of a heart into the ring of the hub | ✔ |
| 2026-12-26 | A black heart behind the hearts to choose from | ✔ |
| 2026-12-26 | Once, the door to a new world stayed closed and Vexx could not move | Not found: it worked in every try since, see [hub](notes/hub.md) |
| 2026-12-26 | The falling blocks in Dragonreach went through Vexx | ✔ All moving objects shove him now, and 19 can crush him, see [links](notes/links.md) |
| 2026-12-26 | Found on the way: burning rocks in four levels did not hurt Vexx | ✔ |
| 2026-12-26 | The seesaw in Timberdale, and other platforms, did not move under the weight of Vexx | ✔ Seesaws, tipping stones, gondolas and rolling logs, see [links](notes/links.md) |
| 2026-12-26 | No boulders fell down the two climbing walls in Timberdale | ✔ |
| 2026-12-26 | Other things that events should make were missing: balls of fire and ice that follow Vexx, cannon balls of the ghost ship, asteroids, pieces of boulders and windows, rain, snow and sand before the camera | ✔ Some are still missing, see [links](notes/links.md) |
| 2026-12-26 | Wind, updrafts and currents pushed nobody, and the water of `waterhead_interior` did not rise | ✔ For Vexx, see [links](notes/links.md) |
| 2026-12-27 | Found while porting: the two burning boulders in Timberdale stood still | ✔ They bounce along their paths, and hurt Vexx |
| 2026-12-27 | Found while porting: a heart for 100 shards that Vexx left lying was gone at his next visit | ✔ |
| 2026-12-27 | Found while porting: the engine in the mechanical head stood still, and tilted objects turned around the wrong axis | ✔ |
| 2026-12-27 | Vexx was missing in the main menu again: his level starts him without collisions, and he fell through the floor | ✔ |
| 2026-12-27 | 102 shards instead of 100 in the first level: those that fly out of the heart are only for the eye | ✔ |
| 2026-12-27 | Darby was missing in the scene in the Hall of Heroes | ✔ |
| 2026-12-27 | "Default" is now the last entry of the options, before "Save options" | ✔ |
| 2026-12-28 | "Default" is gone from the options; "Change Disc" is in its place, for an installed game | ✔ |
| 2026-12-28 | The entry "Graphics" of the options, and the hint of the pause menu, are called "Settings" | ✔ |
| 2026-12-27 | Darby's head was missing beside his messages (`huds/DarbyPopupHead`, code `Synchronized`) | ✔ `Menus::UpdatePopup` |
| 2026-12-27 | Vexx can be heard jumping in the scene with Darby. Not seen again in one try, also not when coming from the first level | ⬜ |
| 2026-12-27 | The first heart: Vexx was missing in the whole scene in the hub, in which he throws the power (`Cinema_Vexx`, mode `hub05`) | ✔ |
| 2026-12-27 | The first burning boulder in Timberdale (`Bouncing_Asteroid`, path 835) flew past the plank ramp | ✔ 2026-12-28: it rolls off its first ledge without a bounce, lands on the ramp and bounces. The rule for the ledge is the port's own |
| 2026-12-28 | Wide screens: the panels of the pause menu and the box of a message stopped short of the edges, and Darby covered the first letters | ✔ The panels reach both edges. The box is in the middle, with two round ends |
| 2026-12-28 | Xbox disc: the "60" sign in the middle of the hub was a solid plate | ✔ A glow no longer fills what a picture cuts out |
| 2026-12-28 | Xbox disc: saving and loading stayed on "Saving..." | ✔ |
| 2026-12-28 | The glow on the hands of Vexx stayed after a heart | ✔ Effects that end with what he does now do so |
| 2026-12-28 | Xbox disc: Darby's face was torn apart when he speaks | ✔ Its expressions are of two lists of vertices |
| 2026-12-28 | The hexagonal metal plates in Timberdale seem not to move | ⬜ They dip 0.08 and come back, as their settings and the original code say. Not compared with a console |
| 2026-12-28 | The PlayStation 2 preview disc does not start a level: "no valid fslash3nocanceltime" | ✔ 2026-12-30: the prototype of November 2002 has [experimental support](notes/discs.md#november-2002-playstation-2-prototype) |
| 2026-12-30 | PlayStation 2 prototype: "Settings" lay on "Vibration" in the options and could not be reached | ✔ `port_entries.cpp` |
| 2026-12-30 | Vexx could jump again for a tenth of a second after an attack that ended in the air | ✔ |
| 2026-12-30 | Android: cliffs, doors and water came one after the other when a level had begun, for about six seconds | ✔ The picture for loading now stays until Aurora has prepared all materials of the level (`IsEverythingPrepared`) |
| 2026-12-30 | Xbox disc: no music in Timberdale after its first scene | ✔ The Xbox version starts it with a link to `admin`, see [sound](notes/sound.md) |
| 2026-12-27 | Darby's messages and voice were missing in all levels, such as at the start of Timberdale: their links are in `AutoSpawnAdministrator` | ✔ `LinkedLevel::AddDarbysMessages` |
| 2026-12-27 | Crash on Windows (`TestTrackingFire`): what hits something can remove itself while its movements are being gone through | ✔ |
| 2027-01-01 | Found while checking all events that make things: no cannon balls, air bubbles, rift effects and glow at his hands, and the button into the maze of `pyramid_below` killed Vexx | ✔ See [links](notes/links.md) and [scenes](notes/scenes.md) |

## How to keep this up to date

1. When a part is finished, change its mark here, and empty or shorten the last column.
2. Change the marks of its functions too, see [FUNCTIONS.md](FUNCTIONS.md).
3. If a milestone changes, edit [`tasks.toml`](progress/tasks.toml) as well.
