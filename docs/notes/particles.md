# Particle effects

How the original game makes, moves and draws smoke, sparks, fire and so on, and how Vexxed does it.

| Part of Vexxed | What it does |
|---|---|
| `src/files/particles.hpp` | Reads the files |
| `src/particles/formula.hpp` | Translates the formulas once, then calculates them |
| `src/particles/emitter_shape.hpp` | Finds a place on the shape of an emitter |
| `src/particles/particle_library.hpp` | Collects everything that an effect needs |
| `src/particles/particle_world.hpp` | Emits, moves and ends the particles, and says what must be drawn |
| `src/particles/trail.hpp` | The trails behind them |
| `src/video/particle_effects.hpp` | Draws them |

To look at one effect, again and again:

    vexxed <disc image> --effect "jinx\ground_blast\ekhitground.eff"

- **Read:** seen directly in the source of [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled) (`src/game`), and
  it fits every file on the disc.
- **Inferred:** a conclusion, not proven.
- **Open:** not known yet.

Everything is "read" unless it is marked. Nothing was compared with the running game yet.

## The files

They are plain text, not the compiled texts of the `.atr` files. The loader is `load_particle.cpp`, the words come from
`text_file.cpp`.

| File | What it is | Main archive | Inner archives |
|---|---|---|---|
| `.eff` | An effect: a list of particles, each with an emitter | 25 | 449 |
| `.emi` | An emitter: where, when and how many particles appear | 42 | 782 |
| `.parx` | A particle: how it looks, moves and ends | 75 | 1345 |

The numbers for the inner archives are different files; most files are in several archives, and those of the main archive are there
too. `vexxed-files <disc image> check` reads all of them, and finds every file that they name.

| Named in the file | On the disc |
|---|---|
| Particle, emitter, effect | `data\particle\` + name + `.parx`, `.emi`, `.eff` |
| Texture `smoke.tga` | `data\textures\particle\smoke001.tgax`, `smoke002.tgax` ... up to the first that is missing |
| Model | `data\particle\meshes\` + name |
| Particle in an event, `$\Data\Particle\a.par` | the same with an `x` at the end; an `.eff` is not changed |

- `num.tga` is only a placeholder of invisible particles. The original loads no texture for an invisible particle.
- An older file may end early: the original then uses standard values. On the disc this happens only for the last value of an
  emitter (87 of 782) and the radius of an effect (321 of 449). Vexxed refuses all other files that end early.
- The original takes the first choice when it does not know a word, such as an alignment. Vexxed refuses the file. No file on the
  disc has such a word.

## Effect

- The first particle of the list is the root. The others are its children and follow it (`effect.cpp`).
- An item without an emitter is one single particle.
- An emitter emits a particle or a whole effect, so effects can be inside each other.

## Emitter

`emit_emit_step.cpp`, `emit_spawn_particle.cpp`, `emit_spawn_update.cpp`; the shapes are in the files `emit_shape_*.cpp`.

1. `chanceOfNone` is tested once, when the emitter starts (`particle_system.cpp`, `Spawn`).
2. The first particle comes after `firstDelay`, the next ones after `delay`, plus or minus `randomDelay`. The random part is chosen
   again each time only with `newDelayEachTime`.
3. A delay below 0.00001 emits everything at once, up to `total` or `alive`. If both are 0, nothing appears.
4. Nothing appears while `alive` particles exist, while the camera is too near or too far, or while the emitter is out of view. The
   last rule does not apply with `evenOutOfView`.
5. Each particle appears with the probability `chance`. The value 0 means always.
6. The place: a point of the shape, then `offset`, then the matrix of the emitter. `points` divides the shape into places, used in
   order or, with `randomPoints`, in any order. With 0 points it is anywhere on the shape.
7. `randomAngle` first turns everything by a random angle up to this value around Z, and by any angle around Y.

`farthestSquared` is a squared distance. 0 becomes the square of 1.1 times the far end of the view, and -1 is no limit.

The disc uses 13 of the 22 shapes: point, circle, line, ball edge, rectangle (also edge), ball, cylinder (also edge), box
(also edge), conic and pyramid edge.

## Particle: time and movement

`particle.cpp`.

- **Speed:** `speed` plus or minus `randomSpeed` is chosen once. The time for all formulas is the age times this speed, or the
  result of `timeFormula`.
- **Lifetime:** `lifetime` plus or minus `randomLifetime`, but only with `endsAfterLifetime`. Otherwise the particle stays.
- **With physics** (1322 of 1345): the position changes by `v*dt + a*dt*dt/2`. The gravity is that of the level, or -9.81, times
  `gravity` and `mass`, each with its random part. Then come `drag`, `maxVelocity` and the same for the rotation.
- **Without physics:** the formulas for position and turn are used. They do nothing with physics.
- **Scale:** the formula if there is one, otherwise from `scale` to `endScale` over the lifetime. -1 keeps an axis as it is.
- **Alpha:** the formula (0 to 1) times fade in, fade out and the fade of the parent.
- **Collision:** only if one of the links has the cause `Collided`. The radius is `collisionRadius` times the third scale.
- **Parent:** with `followsParent` the particle moves with its emitter, otherwise it stays where it appeared. The first particle of
  an effect has no parent: it goes with its object if `FollowActor` says so, whatever `followsParent` is (`CParticle::Spawn`).
- **Models** as particles, such as the blades of Vexx's gloves, use the blending of their own materials, not that of the particle,
  and fade with the opacity of the particle (`Render3DDisplay`).

### Colors

| `colorPick` | Color |
|---|---|
| None | White |
| One | The first color |
| Two | From the first to the second |
| Three | First, second, third; the second is reached at `pulseMiddle` percent |
| Four | From a random mix of the first two to a random mix of the last two |
| Formula | `colorFormula`; no file on the disc uses it |

`colorRamp` changes how fast it goes. Without a pulse, `renderPositionOnly` decides if the color follows the lifetime (207
particles) or stays at one random place between the colors. The name of the switch is that of the original and does not fit this.

### Formulas

`particle_formula.cpp`. Variables: `t` and `tsec` time, `tr` part of the lifetime, `ttd` time left, `tmax`, `ei` number of the
particle, `eir` the same from 0 to 1, `n` number of particles, `pi`, `e`, `rand`. Operators: `+ - * / % \ ^`, comparisons, `|`, `&`
and `!`. Functions: `sqrt sqr rad sin cos tan asin acos atan log ln ceil floor round abs`. Angles are in degrees.

The original has a function for the text of each known formula, and reads the text itself only for the others. In that reader
`ceil` and `floor` are swapped and `rad` does nothing. Twelve uses on the disc are not in the list, such as `7*sin(180*t)`.
**Open:** whether the game really evaluates those twelve.

## Particle: drawing

`particle.cpp`, `render_particle_table.cpp`, `quad_renderer.cpp`.

- A particle is one rectangle with a texture: `scale[0]*scale[2]` wide and `scale[1]*scale[2]` high. Between `nearDistance` and
  `farDistance` of the camera a factor from `nearScale` to `farScale` is added.
- `anchor` is the point of the rectangle at the position of the particle. The turn around Z turns the rectangle.
- 13 particles draw a model instead.
- A texture can hold a grid of pictures (`sheetSide`). `play` and `picturesPerSecond` choose the picture. The original has a mistake
  in the grid of 16 x 16: the tenth row has no height and the next one is too high (`part_def.cpp`).
- The particle is not drawn nearer than `visibleNearSquared` or farther than `visibleFarSquared`.

| `align` | Direction of the rectangle | On the disc |
|---|---|---|
| Screen, ScreenExact | To the camera | 1142, 0 |
| Parent | That of its own matrix | 154 |
| GlobalUp, GlobalDown | Flat on the ground, seen from above or below | 20, 2 |
| GlobalY | Upright, turned to the camera around Y | 18 |
| Collide | **Inferred:** flat on what it has hit | 7 |
| Direction | Along the movement | 2 |
| Position, ParentsAlign | Not used | 0 |

Blending, read in `quad_renderer.cpp`. The original turns the fog to black for the last two.

| `blend` | New color | On the disc |
|---|---|---|
| Normal | texture x alpha + picture x (1 - alpha) | 192 |
| Add | texture x alpha + picture | 1153 |
| Subtract | picture - texture | 0 |
| Multiply, SaturateX2 | **Open:** `quad_renderer.cpp` has no case for them | 0 |

Particles test the depth but do not write it. Both sides are drawn.

Order (`particle_system.cpp`, `Render`): behind, middle, sorted, front; "second render" comes in a later step. Inside a group, the
particles are drawn by texture, normal blending before adding, and the models after the rest. Only "sorted" goes from far to near,
and only one particle on the disc uses it.

## Waiting for children

The loader and the code that uses the switches do not agree (`load_particle.cpp`, `particle.cpp`, `KillButWaitForChildren`).

- With `endsWithoutChildren`, a particle whose time is over becomes invisible, emits nothing more, and ends with its last child.
- With `waitsForChildren`, an emitter does not end before it has emitted something.
- When a particle ends, its children end too (`Remove__5CEmitFv` in `emit_shape_tri.cpp`).

## Simple particles

372 particles have the switch `simple`. The original then uses a lighter code (`emit_simple.cpp`, `simple_particle.cpp`), which only
knows the third scale, the first color, velocity, gravity, fading, the third end scale and the turn around Z. The alpha formula is
calculated once. A port can treat them like the others, but then must ignore the rest of their values.

## Links

39 particles cause something: a cause (`Collided`, `Setup`, `Died`) and events. The code is in `link.cpp` and is the same as for the
objects of a level, but particles do not know the delay, chance or repeats of an event. `MAny`, `MOnly` and `MNever` of a collision
are the materials of the ground: the feet of Vexx drop an invisible particle, and it makes dust on earth, puffs on sand, splashes in
water and sparks on metal.

- A particle meets solid objects of the kinds 1, 2 and 0x8000 (`SetNewPhyPos`), and Vexx, but not the object to which it belongs. A level
  has kind 3. Water is only met where a solid surface is made of it (256), not in regions of water.
- After a hit without `Remove` or `ParticleB` it goes on through the surface.
- Particles with the switch `simple` have no links when an emitter makes them one by one.
- **The port** runs them in `src/particles/particle_world.cpp`; `LevelReactions` tells what is in the way, and plays the sounds and flashes.
  An effect starts at the end of the frame. The balls of Flemblossoms (`Damage`) and the ground blast of Vexx have their own code.
- Missing: the splash of the blast on the platform of Sumo, and bounces inside one
  frame are simpler than in the original (`BouncePhysics`).

## Trails

Ribbons and tubes behind fast things ("swooshes"), `swoosh_definition.cpp`, `swoosh.cpp` and `ribbon_batch.cpp`. All 72 are in one
text file, `data\swooshes\swooshes.swh`, and its values have names. 27 particles name one of them. Vexxed reads the file with
`src/files/trails.hpp` and calculates the trails with `src/particles/trail.hpp`.

- **Points:** the place of the particle is stored `SAMPLE_FPS` times a second. The number is rounded, so at 60 frames a second 20
  become 30. With `USE_SPLINES` the way between them is a curve, and the trail is one point behind.
- **Shape:** 0 is a tube with `VERTS` corners, 1 a ribbon. A ribbon with 4 or more corners is several ribbons through the same
  middle. The newest point has no shape yet, because its direction is known only with the next one, so the trail ends a little behind.
- `ALIGN_SCREEN` turns a ribbon with 2 corners to the camera. `SWIPE_TYPE` puts it on the right or left side of the way.
- **End:** each point lives for `TIME_END_SEG` seconds and fades in the last `TIME_FADE_SEG` of them. The size goes from `SIZE_START` to
  `SIZE_END`. With `FADE_ALL` the whole trail ends after `TIME_END_ALL`. When the particle is gone, the rest ends by itself.
- **Texture:** `TYPE` 0 stretches it over the whole trail, 1 repeats it every `TEX_WIDTH` meters, 2 counts the pieces. `TEXTYPE` 2 has
  no texture. **Inferred:** it is repeated outside its edges.
- **Hot points:** eight trails name one (`HOTPOINT_NAME`), and then lie between the particle and this point of its object. Vexx's
  blows use seven of them, from the claws to the palm. Without the point, such a trail would be meters wide.
- They are drawn after the particles, without changing the depth, and the fog is black for all of them.

## In a level

`links.md` tells how levels and objects start their effects. Vexxed starts those that a level has from the beginning
(`SetupEffects` in `src/game/level_effects.cpp`), as in a new game, where all saved values are 0. Effects of hidden objects are left out, because
nothing can show these objects yet. Those that events start later are made by `MakeEffects` there.

## Limits of the original

The original has a limit for all particles together. When it is reached, it removes others that are less important. `priority` 0 is
the most important and 5 the least (`particle_system.cpp`, `KillForPriority`). A port does not need this, but busy scenes may then show more than the original.

## Open

- What Vexxed does not do yet: the ghosts of a particle (no file uses them) and the fog.
- Vexxed takes 60 frames a second for `previousStep`, which counts frames. **Inferred.**
- Vexxed removes an invisible particle that has nothing more to do. The original keeps it until the level ends.
- `postEffect` (17 kinds of particles) bends the picture behind it: hot air, the rings and waves around Vexx in water, the ripple of his blows, drops. The original draws them on a gray picture and uses that as an indirect
  texture. Aurora has none, so the port draws each one as a grid of 16 by 16 cells with a copy of the picture (`src/particles/hot_air.hpp`). Not done: the fog on them, those that the original draws once more after the texts, and
  overlaps when more than 24 are seen at once. **Inferred:** red moves to the side and green up or down; almost all their textures are gray, where both are the same.
  With an Xbox disc they are invisible, because it has some that fill the screen, such as `screeneffects\dreamy` in the training level.
- Whether `linearForces` and `nonlinearForces` do anything. No code that asks for them was found either.
