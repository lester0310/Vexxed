# Every function of the original game

This list says what the port has of the original's code, function by function. **It decides what is built next**, in the order of
[the plan](notes/next-steps.md). Playing, and the [81 hearts](notes/hearts.md), only check the result. [PORTING-PROGRESS.md](PORTING-PROGRESS.md) describes the same work the way a player sees it.

The functions come from the finished decompilation, Vexx Decompiled `690cd911` of 2026-12-26. The lists are text files, one for each area:
[docs/progress/functions](progress/functions). They have 10,715 functions, one fewer than Vexx Decompiled counts: that one has no name of its own.

| Mark | Meaning |
|---|---|
| `ported` | The port has code that does the same job. The note says where |
| `partly` | The port has it, but what the note names is missing or different |
| `missing` | The port does not do this |
| `unchecked` | Nobody has compared it with the port yet, or it could not be decided |
| `replaced` | Something else does its job: standard C++, Aurora, SDL, or the port's own way to load and draw |
| `unneeded` | For debugging, never used, or only for the console. The note says why |
| `generated` | Made by the compiler: lists, destructors, start-up code |
| `small` | Up to 8 instructions, usually to give or keep one value. It belongs to the thing that it is a part of |

**`ported` does not mean "the same as the original".** The port is written anew, so a function can be there and still behave differently.
The marks of 2026-12-26 come from reading both sources, and for small functions often only from the name and what surrounds it. Eight of the `ported` ones were
read a second time, and all were right. That is a small sample, so expect some wrong marks. Only the hit test was run against the original code
([compare_speed.py](../tools/compare_speed.py)).

**A file is finished** when none of its functions is `partly`, `missing` or `unchecked`.

## How to keep this up to date

1. When a function is ported, change its mark and note in [docs/progress/functions](progress/functions).
2. Run `python3 tools/list_functions.py`, then `python3 tools/generate_dashboard.py`.
3. After a change in Vexx Decompiled, run `python3 tools/list_functions.py --decomp <folder>`. It reads names, files and sizes again, and keeps the marks.
4. When an area has nothing open, set its task in [tasks.toml](progress/tasks.toml) to `done`. The dashboard refuses that earlier.

## Overview

<!-- functions:start -->
| Area | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| [Libraries and memory](progress/functions/libraries.tsv) |  |  |  |  | 2715 |
| [Vexx](progress/functions/vexx.tsv) | 436 | 89 | 80 | 1 | 125 |
| [Cameras](progress/functions/cameras.tsv) | 151 | 25 | 36 |  | 125 |
| [Bosses](progress/functions/bosses.tsv) | 289 | 22 | 85 | 2 | 338 |
| [Creatures](progress/functions/creatures.tsv) | 392 | 70 | 50 |  | 550 |
| [Small games](progress/functions/small-games.tsv) | 80 | 13 | 6 | 3 | 60 |
| [Links: what reacts to what](progress/functions/links.tsv) | 404 | 52 | 92 |  | 146 |
| [Collision](progress/functions/collision.tsv) | 41 | 24 | 6 |  | 102 |
| [Animation and faces](progress/functions/animation.tsv) | 36 | 3 | 8 | 1 | 65 |
| [Particles and trails](progress/functions/particles.tsv) | 419 | 24 | 16 |  | 294 |
| [Sound](progress/functions/sound.tsv) | 44 | 27 | 13 |  | 141 |
| [Menus, display and saving](progress/functions/menus.tsv) | 119 | 11 | 11 |  | 341 |
| [Movies](progress/functions/movies.tsv) | 4 |  | 2 | 10 | 32 |
| [Reading the game's files](progress/functions/files.tsv) |  |  |  |  | 184 |
| [Drawing](progress/functions/drawing.tsv) | 216 | 48 | 49 |  | 594 |
| [Levels, objects and machines](progress/functions/levels.tsv) | 459 | 237 | 49 |  | 648 |
| **All 10,715 functions** | 3090 | 645 | 503 | 17 | 6460 |

### Vexx

9 of 16 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `PlayerObject.cpp` | 347 | 71 | 71 |  | 82 |
| `PlayerAttack.cpp` | 7 | 9 | 1 |  | 11 |
| `BasicPhysics.cpp` | 4 | 2 |  | 1 |  |
| `AngularPhysics.cpp` | 5 | 1 |  |  | 1 |
| `PlayerParms.cpp` | 11 | 3 | 4 |  | 5 |
| `PlayerProxy.cpp` |  |  | 4 |  | 6 |
| `FloatingPhysics.cpp` |  | 3 |  |  |  |

### Cameras

9 of 17 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `FreeFollowCameraBehavior.cpp` | 30 | 9 | 8 |  | 16 |
| `MiniGameCameraBehavior.cpp` |  |  | 16 |  | 2 |
| `BlendedCamera.cpp` | 21 | 4 |  |  | 11 |
| `JinxedCamera.cpp` | 23 | 6 | 9 |  | 12 |
| `ThirdPersonCamera.cpp` | 11 | 2 | 2 |  | 7 |
| `CameraPathBehavior.cpp` | 7 | 2 | 1 |  | 3 |
| `CameraVectorBehavior.cpp` | 6 | 1 |  |  | 3 |
| `LetterBoxBars.cpp` | 4 | 1 |  |  | 4 |

### Bosses

1 of 8 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `Mummy.cpp` |  |  | 45 |  | 39 |
| `Sumo.cpp` | 63 | 6 | 34 |  | 78 |
| `Yabu.cpp` | 170 | 11 | 3 |  | 181 |
| `Rex.cpp` | 22 | 1 | 2 |  | 17 |
| `YabuGuard.cpp` | 21 | 4 |  |  | 16 |
| `VexxDeity.cpp` |  |  |  | 2 | 2 |
| `Hulk.cpp` | 10 |  | 1 |  | 4 |

### Creatures

19 of 36 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `Creature.cpp` | 88 | 43 | 6 |  | 119 |
| `GooBeast.cpp` | 5 |  | 11 |  | 9 |
| `TerrainAvoidanceCone.cpp` |  | 6 |  |  | 3 |
| `VexxAI.cpp` | 8 | 1 | 7 |  | 15 |
| `Shark.cpp` | 10 |  | 2 |  | 5 |
| `NavData.cpp` | 5 | 3 | 4 |  | 17 |
| `Whisper.cpp` | 30 | 3 |  |  | 20 |
| `Flymbee.cpp` | 8 | 4 | 5 |  | 24 |
| `CinemaDarby.cpp` |  |  | 12 |  | 6 |
| `HobbleTrod.cpp` | 11 | 1 |  |  | 7 |
| `BlastBug.cpp` | 18 | 3 |  |  | 6 |
| `Sliph.cpp` | 28 | 1 |  |  | 64 |
| `ShadowCreep.cpp` | 36 | 2 |  |  | 39 |
| `BoulderDasher.cpp` | 21 | 2 |  |  | 19 |
| `CreatureAnimationOverlays.cpp` |  |  | 1 |  | 2 |
| `Podling.cpp` | 9 |  | 2 |  | 11 |
| `NavLink.cpp` | 3 | 1 |  |  | 8 |

### Small games

2 of 7 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `Referee.cpp` | 21 | 4 | 1 |  | 19 |
| `RingsGameReferee.cpp` | 16 | 4 | 1 |  | 6 |
| `FallAwayGameReferee.cpp` | 10 | 3 | 2 | 3 | 6 |
| `CountdownDisplay.cpp` | 13 | 2 | 1 |  | 3 |
| `JinxedMiniGameAI.cpp` | 3 |  | 1 |  | 11 |

### Links: what reacts to what

9 of 19 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `PredefinedLinkEvents.cpp` | 189 | 29 | 35 |  | 55 |
| `GameEvents.cpp` | 25 | 6 | 21 |  | 9 |
| `Calculator.cpp` | 1 | 7 | 6 |  | 3 |
| `PredefinedLinkCauses.cpp` | 80 | 2 | 18 |  | 16 |
| `PredefinedLinkConditionals.cpp` | 30 | 3 | 4 |  | 12 |
| `LinkEvent.cpp` | 22 | 2 | 1 |  | 11 |
| `GameCauses.cpp` | 9 | 1 | 3 |  | 4 |
| `GameConditionals.cpp` |  |  | 3 |  |  |
| `Counters.cpp` | 2 | 2 |  |  |  |
| `Link.cpp` | 8 |  | 1 |  | 4 |

### Collision

7 of 16 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `CollisionGeometry.cpp` | 3 | 9 |  |  | 6 |
| `Intersection.cpp` | 3 | 1 | 4 |  | 7 |
| `BoxCollisionPart.cpp` | 1 | 5 | 1 |  | 2 |
| `CollisionOctree.cpp` | 17 | 2 |  |  | 15 |
| `CollisionPart.cpp` | 2 | 2 |  |  | 5 |
| `SphereCollisionPart.cpp` | 3 | 1 | 1 |  | 5 |
| `Collision.cpp` | 7 | 2 |  |  | 3 |
| `CollisionSubspace.cpp` |  | 1 |  |  | 1 |
| `OctreeCollisionPart.cpp` | 4 | 1 |  |  | 4 |

### Animation and faces

7 of 11 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `SimpleAnimations.cpp` |  |  | 6 |  | 6 |
| `Anim.cpp` | 15 | 1 | 1 |  | 10 |
| `AnimTimer.cpp` | 3 | 1 | 1 | 1 | 4 |
| `Morph.cpp` | 8 | 1 |  |  | 6 |

### Particles and trails

19 of 33 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `Particle.cpp` | 34 | 7 | 12 |  | 19 |
| `Emit.cpp` | 31 | 4 | 2 |  | 11 |
| `SwooshSystem.cpp` | 22 | 2 |  |  | 5 |
| `ParticleSystem.cpp` | 5 | 1 |  |  | 20 |
| `LightningBolt.cpp` | 9 | 2 |  |  | 8 |
| `simple_particle.cpp` | 3 | 1 |  |  |  |
| `ParticleContainer.cpp` | 3 | 1 | 1 |  | 4 |
| `SpringManager.cpp` | 9 | 1 |  |  | 1 |
| `EmitSimple.cpp` | 5 | 1 |  |  | 7 |
| `ParticleFormulaHandler.cpp` | 4 | 1 |  |  |  |
| `lightning_inlines.cpp` |  | 1 |  |  | 17 |
| `Attachment.cpp` | 3 | 1 |  |  | 1 |
| `EmitDef.cpp` | 3 | 1 |  |  |  |
| `particle_glue.cpp` | 3 |  | 1 |  |  |

### Sound

4 of 8 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `AudioInstance.cpp` | 8 | 8 | 1 |  | 18 |
| `Sounds.cpp` | 27 | 16 | 10 |  | 12 |
| `SoundInfo.cpp` |  | 1 |  |  | 3 |
| `SoundManager.cpp` | 6 | 2 | 2 |  | 7 |

### Menus, display and saving

22 of 32 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `GC_Input.cpp` | 5 | 1 | 3 |  | 13 |
| `Widget.cpp` | 25 | 2 |  |  | 25 |
| `LoadingScreen.cpp` |  |  | 3 |  | 1 |
| `HealthMeter.cpp` | 9 | 1 |  |  | 5 |
| `PowerBar.cpp` | 6 | 1 |  |  | 3 |
| `TextGroups.cpp` | 10 | 2 |  |  | 18 |
| `GameControllers.cpp` | 3 |  | 2 |  | 12 |
| `splash_screen.cpp` |  | 1 |  |  |  |
| `InputManager.cpp` | 4 | 1 | 1 |  | 7 |
| `MascotSavedGame.cpp` | 6 | 2 | 2 |  | 12 |

### Movies

2 of 4 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `VideoActor.cpp` |  |  |  | 10 | 1 |
| `StreamingVideoManager.cpp` | 4 |  | 2 |  | 6 |

### Reading the game's files

4 of 4 files are finished.

### Drawing

39 of 60 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `Portal.cpp` | 11 | 19 | 2 |  | 39 |
| `render_stage.cpp` | 2 | 1 |  |  |  |
| `DynamicMeshBase.cpp` | 21 | 10 | 2 |  | 14 |
| `ShimmerEffectPS2.cpp` |  |  | 5 |  | 1 |
| `WaterMeshBaseResource.cpp` |  |  | 13 |  | 10 |
| `WaterMeshResource.cpp` |  |  | 8 |  | 9 |
| `static_mesh_resource.cpp` | 7 | 2 |  |  | 22 |
| `AlphaManager.cpp` |  | 5 |  |  | 6 |
| `MaterialManager.cpp` | 13 | 2 |  |  | 55 |
| `Material.cpp` |  | 2 | 1 |  | 5 |
| `GC_MaterialManager.cpp` | 7 | 2 | 1 |  | 13 |
| `RenderOptimizer.cpp` |  | 2 |  |  | 7 |
| `ShimmerEffect.cpp` |  |  | 2 |  | 1 |
| `Layer2.cpp` | 7 | 2 |  |  | 35 |
| `SkyBackdrops.cpp` | 5 |  | 8 |  |  |
| `StaticMeshBase.cpp` |  |  | 2 |  | 1 |
| `portal_renderer.cpp` | 3 | 1 |  |  | 10 |
| `ScreenSlash.cpp` |  |  | 2 |  | 4 |
| `Mesh.cpp` | 4 |  | 1 |  | 61 |
| `Materials.cpp` |  |  | 1 |  | 5 |
| `MeshLoader.cpp` |  |  | 1 |  | 4 |

### Levels, objects and machines

39 of 68 files are finished.

| File with something to do | ported | partly | missing | not checked | nothing to port |
|---|---:|---:|---:|---:|---:|
| `Actor.cpp` | 166 | 95 | 12 |  | 97 |
| `MachineConnection.cpp` | 5 | 13 | 2 |  | 1 |
| `Level.cpp` | 62 | 24 | 4 |  | 82 |
| `Region.cpp` | 21 | 6 |  |  | 6 |
| `Game.cpp` | 21 | 31 | 3 |  | 71 |
| `JinxedGame.cpp` | 28 | 8 | 7 |  | 34 |
| `ActorTypeInfo.cpp` | 16 | 4 |  |  | 9 |
| `MoveBehaviour.cpp` | 3 | 3 |  |  | 4 |
| `BounceBehaviour.cpp` | 3 | 3 |  |  |  |
| `JinxedLevel.cpp` | 1 | 7 |  |  | 10 |
| `AutoSpin.cpp` |  | 4 |  |  | 1 |
| `BasePath.cpp` | 15 | 1 | 1 |  | 8 |
| `PlatformBehaviour.cpp` | 7 | 6 |  |  | 2 |
| `PathFollower.cpp` | 23 | 2 | 1 |  | 14 |
| `GameHUD.cpp` | 5 |  | 7 |  | 7 |
| `Prop.cpp` |  | 2 |  |  | 11 |
| `WaterActor.cpp` |  |  | 5 |  | 2 |
| `LevelFragments.cpp` | 3 | 7 |  |  | 9 |
| `engine_level_runtime_tail.cpp` |  | 3 |  |  | 56 |
| `LevelEntryTasks.cpp` |  |  | 5 |  | 2 |
| `DamageBehaviour.cpp` | 3 | 3 |  |  | 1 |
| `ActorDrawInfo.cpp` |  | 5 |  |  | 3 |
| `ActorModeDetails.cpp` |  | 1 |  |  | 8 |
| `GameMaterial.cpp` |  | 3 |  |  | 2 |
| `WindShip.cpp` |  |  | 2 |  | 2 |
| `ActorHealth.cpp` |  | 3 |  |  |  |
| `ActorCreation.cpp` |  | 1 |  |  |  |
| `ActorUpdateInfo.cpp` |  | 1 |  |  | 1 |
| `Generator.cpp` | 10 | 1 |  |  |  |
<!-- functions:end -->
