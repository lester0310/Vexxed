# Links: what reacts to what in a level

Almost everything that reacts in the game is described in its files, by "links": a cause (`Setup`, `Time`, `Collided`, ...),
conditions, and events (`Play sound`, `SpawnParticle`, `Remove`, ...).

- **Read:** seen directly in the source of [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled) (`src/game`), or
  counted in the files of the disc.
- **Inferred:** a conclusion, not proven.
- **Open:** not known yet.

Everything is "read" unless it is marked. Nothing was compared with the running game yet.

## How effects start

**An `.eff` or `.par` of a level or an object always starts by a link with the event `SpawnParticle`.** There is no field of an
object that names an effect. The disc has 3270 such events.

| Where the link is | Cause | Events |
|---|---|---|
| Animation (`link_lists` of an `.atr`) | `Time` | 1606 |
| Object of a level (`.ati`) | `Name` 315, `Setup` 235, `Counter` 120, `Entered` 117, `JHit` 105, `Collided` 95, `Timer expired` 59, others | 1237 |
| Type of object (`links` of an `.atr`), for all of its objects | `Setup` 103, `Name` 81, `Died` 58, `ModeChange` 45, `UpSt` 39, `Collided` 28, others | 427 |

- **What is there from the start of a level** are the links with `Setup`: 338 events. Read both the `.ati` (the object itself)
  and the `.atr` of its type. The level is an object too, so `links` in its own `.atr` count as well.
- `Setup` comes once, when the object begins (`CActor::Begin`, `actor_collision_response.cpp`): first the object, then its
  children. An object that is spawned later gets its own `Setup` then.
- **Actor code** does not name effects. It sends the cause `Name` with a word, such as `HitGroundParticleSpawn` in `Flopper.cpp`,
  and a link of the type starts the effect.
- **Lightning** is the only exception found: the event `LtngTrig` (67) names a `.par` in `pfn`, and `lightning.cpp` starts it for
  the trail (swoosh) of each branch.
- **Particles** start others with the same event, in the links of their `.parx`; see the end of this section.

The name is `$\Data\Particle\...` with `.eff` (2681) or `.par` (588). One event has no name and does nothing. A `.par` is started as an effect with this one
particle and no emitter (`particle_container.cpp`, `SpawnParticle`).

### Where it is placed

`actor_grid_and_links.cpp`, `SpawnParticle`; the names of the parameters are in `scene_particles_link_events_suite.cpp`.

The effect belongs to the target of the event (`eS` and `TargetId`, see below), not always to the object with the link: in
`.ati` files 685 of 1237 go to another object. In a type or an animation it is mostly the object itself.

| Parameter | Meaning |
|---|---|
| `HPX` | Number of the hot point, counted from 0, in `HotPs` of the **target's** `.atr`. Missing or -1: none |
| `HPName` | Name of the hot point; only used if `HPX` is missing |
| `FollowActor` | 1: it moves with the object or hot point. 0: it stays where it started |
| `OffsetRelative` | 1: it takes the turn (and scale) of the object or hot point. 0: only the position, the axes stay those of the world |
| `UseOffset` | 1: use the six numbers below. 0: ignore them (31 events have an offset that is not used) |
| `OffsetX`, `Y`, `Z` | Meters |
| `OffsetPitch`, `Yaw`, `Roll` | Degrees around x, y, z; applied in the order z, x, y |
| `MimmicSource` | 1: afterwards take place, turn and scale of the source (8 times) |
| `AddSourceVelocity` | 1: add the velocity of the source (7 times) |
| `F` | 1: at the point of the last collision, without a turn, belonging to no object. 2: ends with the mode. 4: only for particles |
| `AR` | What becomes of it when its object ends, see below |
| `NN` | A name that is given to the object together with the effect (used once) |

`O` is the matrix of the object, `H` that of the hot point, `T` the turn and `P` the move of the offset. Vectors are rows, so the
left one is applied first.

| `FollowActor` | `UseOffset` | `OffsetRelative` | No hot point | Hot point |
|---|---|---|---|---|
| 0 | 0 | 0 | position of `O` | position of `H` |
| 0 | 0 | 1 | `O` | `H` |
| 0 | 1 | 0 | `T`, at position of `O` + `P` | `H`; the offset is ignored |
| 0 | 1 | 1 | `O T`, at position of `O` + `P` turned like `O` | the same; the hot point is ignored |
| 1 | 0 | 0 | each frame: position of `O` | each frame: position of `H` |
| 1 | 0 | 1 | each frame: `O` | each frame: `H` |
| 1 | 1 | 0 | `T P`, then each frame position of `O` | does not make sense, see below |
| 1 | 1 | 1 | `T P`, then each frame `O` | `T P`, then each frame `H` |

- In the row 0, 1, 1 the turn comes after that of the object, so it is around the axes of the world. When it follows (1, 1, 1),
  the turn comes first, around the axes of the object.
- With `FollowActor` 1 and `AR` 1 (75 events) it is placed once like one that follows, and then let go. **Inferred:** it stays there.
- Following with offset and hot point, but not relative, would add the position of the hot point twice. No event on the disc does it.
- A hot point with a number that the type does not have gives the origin of the level. That is a mistake in the data, not a place.
- After this comes the matrix of the effect's own first item, if it has one (`effect.cpp`, `Spawn`): item first, then this matrix.
- **Hot points** ("dummies", `hot_points.cpp`): `HotPs` with `HotP` + name in the `.atr`; `Bone` is the number of the bone, `Link` only
  its name, `Pos` the place. With a bone and a model that is animated, the matrix is that of the bone (`GetHotPoint`). Otherwise
  `Pos` is relative to the object, with its scale and turn.

### When it ends

1. **By itself**, by the rules of `particles.md`: `total` of the emitter, `lifetime` of the particles. Many effects at the start
   of a level never end.
2. **With its object** (`EndFollowingParticles`). This happens to all effects that belong to the object, whether they follow or not,
   when it is removed or its model is loaded anew, and by the event `ParR` with `A` 0 (42 times). `AR` decides:

   | `AR` | Then | Events |
   |---|---|---|
   | 0 | The effect ends at once, with its particles | 2448 |
   | 1 | Nothing. It never belonged to the object: it does not follow, even with `FollowActor` 1 | 720 |
   | 2 | It stops following and emits nothing more; the particles that exist live on | 18 |
   | 3 | It stops following, and goes on where it is | 84 |

3. **With the mode**: with bit 2 of `F`, as soon as the object gets another mode (`SetMode`).
4. **Hidden** objects (`Hide`, `Turn invisible`, too far away) keep their effects. They go on but are not drawn, until the object
   is shown again (`SuppressParticles`). With `AR` 1 they are always drawn.
5. There is no event that ends one single effect.

### Delays and repeats

The event has the usual parameters of all events, which effects use often: `eD` seconds of delay (612 times), `eR` more than
one start (166 times), `eF` only for some consoles. An `eF` that is not 0 needs bit 8 for the GameCube: 12 and 14 are for it, 1, 4 and 16 are not.

### Effects that a particle starts

The same event in a `.parx` (`Apply` for a particle, `scene_particles_link_events_suite.cpp`) has its own rules:

- `FollowActor` 1: the matrix of the particle; 0: only its position. It is placed once, and does not follow the particle. `HPX`
  and `OffsetRelative` are not used.
- `UseOffset` adds the move in the axes of the world, then turns the whole matrix, its position too. The latter looks like a mistake.
- `KillAfter` 1: the particle ends after it.
- `F` 4: at the object that was hit, turned like the surface, and it then moves with that object.
- It belongs to the same object as the particle, except with `AR` 1.
