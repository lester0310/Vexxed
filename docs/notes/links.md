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
  its name, `Pos` the place. With a bone and a model that is animated, `Pos` is measured from the bone, in the directions of the
  bone. The turn is how far the bone has turned since the model was at rest (`GetHotPoint`, `EvaluateHotPoints`; the matrices of the
  bones there are those that move the vertices). `end_blade_r` of Vexx shows it: it is 0.72 m from his glove, towards the hand. Otherwise `Pos` is relative to the
  object, with its scale and turn.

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
   is shown again (`SuppressParticles`). With `AR` 1 they are always drawn. The same is true from the start for objects with
   `Invisible` or `Hide` in the `.ati`. The setting 64 in `A_SOFF` makes an object invisible too, but not its effects. Two creatures
   (`Flopper.cpp`, `Sliph.cpp`) always show their effects.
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

## The files

Counted with `vexxed-files <disc> links`; a type that is stored several times counts once, and what is only for other consoles is
left out. (The numbers in the section above are of a first count, with the events for other consoles.)

| | Objects (`.ati`) | Types (`.atr`) | Animations (in `.atr`) |
|---|---|---|---|
| Files or parts read | 17577 | 1542 | |
| Links | 8823 | 1422 | 2480 |

No file was unreadable. Left out: 13 links and 85 events for other consoles, 33 links without events and one cause without an event.
Unknown: only `Unspecified` (one cause, 4 events), which the game does not know either.

`src/files/links.hpp` describes how links are stored. Names are compared without regard to capital letters.

## Rules for all links

`link.cpp`, `link_cause.cpp`, `link_event.cpp`, `actor_grid_and_links.cpp` (`HandleCause`).

**Causes**

| Parameter | Meaning |
|---|---|
| `cM` | Only while the object is in this mode |
| `cR` | Seconds until it can happen again; below 0: never again. The links with `Time` ignore it |
| `cP` | Consoles, bits; 4 is the GameCube, 0 all |
| `cC` | Conditions: 0 all must hold, 1 any, 2 none |

- First come the links of the object, then those of its type. Among them, causes are tried in the order of the numbers of `CauseKind`, else
  as in the file.
- **`Time`** is counted in the unit of the animation. `Time` links without an animation use a clock of the object, which begins again after
  `ANIM_TIME`.

**Events**

| Parameter | Meaning |
|---|---|
| `eS`, `TargetId`, `eA` | The target: 0 the object `TargetId` (0: itself), 1 the other object of the cause, 2 the player, 3 the camera, 4 the level, 5 the finger of this object, 6 of `TargetId`, 7 and 8 what they made last, 9 to 12 what they are fixed to, 13 to 17 the fingers of the level, 18 and 19 what is chosen in a menu now and before, 20 `TargetId`, its finger, the finger of that and so on, 21 all with the name `eA` |
| `eE` | The source, in a similar way. Few events use it |
| `eD`, `eX` | Delay, and how much it may differ. Below 0: frames of 1/60 second |
| `eR` | How often it happens; below 0 for ever |
| `eP` | Chance in percent. Above 0: at most one of these events of the link happens. Below 0: each decides alone |
| `eL` | Only in this round of the animation; below 0 only in the first ones |
| `eF` | Consoles, bits; 8 is the GameCube (**not** 4 as for causes), 0 all. Bit 1 is used nowhere |
| `Mode` | Only while the object is in this mode |

- Without a delay, all repeats fall together and it happens once. With a delay and repeats, the first time is at once. With
  a delay alone, it is after the delay.
- An event with a delay and `eP` below 0 can also happen at once, besides later. That looks like a mistake; the port does the same.
- A **finger** is an object that another one points to; the event `Finger` sets it.
- The number of an object is its `Id`. If two objects of a level have the same, the last one gets the events.

**Conditions** have a target too (`lcT`, `TargetId`). If it does not exist, the condition is false for `cC` 0 and does not count otherwise.
Tests with `C`, `V1`, `V2`:

| `C` | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|---|---|---|---|
| Whole numbers | = | not | < | <= | > | >= | `V1` or `V2` | neither | between | outside |
| Others | = | not | < | <= | > | >= | between | outside | | |

## Causes

`predefined_link_causes.cpp`, `link_event_parameters.cpp`. "Bits" are sums of 1, 2, 4 and so on.

| Cause | Objects | Types | Animations | Meaning |
|---|---|---|---|---|
| `Time` | 0 | 0 | 2480 | The time of the animation, or of the clock of the object, reaches `Time`. Frames of the animation file or seconds; see "Time" below |
| `Setup` | 1857 | 260 | 0 | The object begins, once |
| `Name` | 1278 | 321 | 0 | Somebody sends it the word `Name`: the event `Name.` or the code of an object |
| `Entered` | 1249 | 3 | 0 | Another object came into it: `Types` (any of these kinds, the bits of `TYPE`), `S` its type, `N` its name; empty or 0 fits all |
| `Collided` | 820 | 99 | 0 | It touched another object: `Types`, `S`, `N`, and for the material that was hit `MAny` one of these bits, `MOnly` all of them, `MNever` none |
| `Exited` | 639 | 12 | 0 | The other object left; as `Entered` |
| `History` | 336 | 60 | 0 | A value of the saved game changed: item `HstF` and `Itm` (empty: that of the object), `Comp` and `Val` compare the new value. All saved values are also told when the level begins; `IoS` 1 (usual) ignores that |
| `CoBu` | 381 | 13 | 0 | A button: `C` 0 pressed, 1 released, 2 held, 3 up; `Any` one of these, else `B`; `Down` and `Up` must be held or free. `APs`, `AGc` were not followed |
| `Embarked by` | 368 | 20 | 0 | Another object stands on it now; as `Entered` |
| `Timer expired` | 334 | 16 | 0 | Its timer is over (event `Timer`) |
| `Level.` | 200 | 76 | 0 | Something with the level itself: `An` one of these bits, `On` all of them. **Open:** the bits |
| `ModeChange` | 41 | 207 | 0 | It does something else now: `Old`, `New`, names of `MODES`; empty fits all |
| `Counter` | 217 | 0 | 0 | Its counter `N` got a value: `C` and `V` compare the new one, `OC` and `OV` the old one. 0 =, 1 not, 2 <, 3 <=, 4 >, 5 >=; without `C` it is 5 |
| `Platform` | 194 | 0 | 0 | A platform that sinks: `C` 1 is down, 2 is up again |
| `JHit` | 62 | 98 | 0 | Vexx hit it, or it was in the way. The original tells it and Vexx; the port tells Vexx only about creatures: `Atta` one of these attacks, `Kind` 1 with damage, 2 without, and 4 or 8, 16 or 32 in the same way for two other facts; all must fit. `Over` 2: other links of this kind do not happen (3 times) |
| `PathArrive` | 153 | 3 | 0 | It reached a point of its path: `Node` from 1, 0 any, below 0 the last; `PN` name of the path |
| `PathDepart` | 136 | 0 | 0 | It left a point of its path. `Node` is compared with the point that comes next |
| `Died` | 53 | 55 | 0 | It has no health left |
| `Focus` | 88 | 4 | 0 | A part of a menu: `C` 1 is chosen now, 2 no longer, 0 both |
| `MemU` | 88 | 0 | 0 | Memory card: `C` what was asked, `S` how it ended: see [menus](menus.md) |
| `UpSt` | 12 | 63 | 0 | The game begins (`C` 1) or stops (2) to move it, by its distance |
| `Vmsg` | 57 | 2 | 0 | A message for the player is over: `S` its number, always 0. **Inferred** |
| `Taken` | 30 | 28 | 0 | Somebody took it |
| `Todr` | 28 | 30 | 0 | The time of day enters or leaves a range: from `D`, `H`, `M` (below 0: every day, every hour) for `DC`, `HC`, `MC`; `C` bits for which changes |
| `Was reset` | 42 | 16 | 0 | By the event `Reset` |
| `Disembarked by` | 38 | 1 | 0 | Another object no longer stands on it; as `Entered` |
| `Turned off` | 29 | 0 | 0 | It was turned off |
| `AnimEnd` | 6 | 14 | 0 | The animation is over |
| `Damaged` | 9 | 7 | 0 | It lost health: `Types` of the other, `K` one of these kinds of damage, `nK` none of these; `HealthCondition` 0 always, 1 =, 2 not, 3 <, 4 <=, 5 >, 6 >= `HealthValue`, after the damage |
| `ParentModeChange` | 13 | 3 | 0 | As `ModeChange`, for the object to which it belongs |
| `PlUse` | 14 | 0 | 0 | The player used it, see "Things that Vexx uses" |
| `Jcntdwn` | 13 | 0 | 0 | A countdown is over: `N` its name |
| `Spawned` | 11 | 0 | 0 | It made another object (`SpawnActor`): `Types`, `S`, `N` of the new one |
| `Turned on` | 11 | 0 | 0 | It was turned on |
| `JCHit` | 0 | 6 | 0 | A creature hit Vexx, for both of them: `A`, `O`, `K` as `Atta`, `Over`, `Kind` |
| `VidStr` | 6 | 0 | 0 | A film is over: `VN` its name |
| `Sound` | 2 | 3 | 0 | A sound came to its end: `SC` its place, counted from 0 (events count from 1), `LG` 0 the object, 1 the level (then all hear it), 2 the game. A sound that was stopped does not tell |
| `Dropped` | 3 | 1 | 0 | Somebody dropped it: `T`, `S`, `N` as `Types`, `S`, `N` |
| `Contr` | 2 | 0 | 0 | Controllers plugged in or out: `C`, `Co` |
| `Held` | 1 | 0 | 0 | Somebody holds it |
| `KeySeq` | 1 | 0 | 0 | Its lock with buttons opens |
| `Tod` | 0 | 1 | 0 | The time of day is `D`, `H`, `M`; below 0 fits all |
| `Unspecified` | 1 | 0 | 0 | Not known to the game; never happens |

## Conditions

`predefined_link_conditionals.cpp`.

| Condition | Objects | Types | Animations | Meaning |
|---|---|---|---|---|
| `lc_ch` | 872 | 48 | 0 | A channel `Ch` of the object, such as its place or a value of its own |
| `lc_hist` | 570 | 154 | 0 | The item `H`, `N` of the saved game; bits 1 and 2 of `F`: `V1` and `V2` are numbers of counters |
| `lc_count` | 237 | 6 | 0 | Its counter `N`; false if it has none |
| `lc_mode` | 147 | 66 | 0 | What it does: `C` 0 is `M`, 1 is not `M` |
| `lc_lang` | 105 | 1 | 0 | The language (`L`, bits) and the kind of television (`V`, bits): `C` 0 one of the languages, 1 none |
| `lc_tod` | 0 | 44 | 0 | The time of day against `T1` and `T2`: `C` 0 between, 1 not between, 2 before `T1`, 3 before `T2`, 4 after `T2`, 5 after `T1`; also over midnight |
| `lc_grnd` | 24 | 9 | 1 | What it stands on or touches: `An` one of these bits, `Al` all, `Ne` none. 1 on the ground. **Open:** 2, 4, 8. The port knows it only of Vexx |
| `lc_iv` | 3 | 9 | 0 | A number that the game keeps for this object while it runs |
| `lc_level` | 0 | 4 | 0 | Bits `C` for the level `LN`: 1 is loaded, 2 is waiting, 4 is running, 8 a change is planned, 16 none is planned |
| `lc_vsc` | 0 | 3 | 0 | How often a creature was stunned (`GameConditionals.cpp`), for the rewards of a combo: `V` 2 the blows since it could last move. `C` is 0 not nothing, 1 nothing, then the usual tests |

## Events

`link_events_front.cpp`, `link_events_part2.cpp`, `link_events_tail.cpp`, `scene_particles_link_events_suite.cpp`,
`post_effect_link_events.cpp`; those for Vexx (`j...`) are created in `cgameevent_createlinkevent.cpp` and are in small files of their
own. **Inferred** here means: from the names, not from the code.

| Event | Objects | Types | Animations | Meaning |
|---|---|---|---|---|
| `Play sound` | 5814 | 1265 | 1343 | See `sound.md` for `SoundFile`. `A` bits: 1 play, 2 stop, 4 pause, 8 go on, 16 forget, 32, 64, 128 change volume, pitch, side; 0x100, 0x200 silence the object and undo it; 0x400, 0x800 all sounds; 0x4000 stop all of the level. `LG` whose: 0 target, 1 level, 2 game. `SC` place in its list. `F` 1 at the contact, 2 by the material that was hit, 4 by that of the ground, 8 with `DV` as the distance. `FI`, `FO` fade in and out; `VV`, `PiP`, `PaP` volume, pitch, side in `VT`, `PiT`, `PaT`; `HPN` hot point, `OX`, `OY`, `OZ` offset |
| `ChCh` | 7502 | 696 | 11 | Changes a channel (a number of the object: place, turn, size and so on) `TaCh`: `App` 0 set, 1 add, 2 multiply; `V` value, `RV` random part, `M` times this channel of the calculator, `Min`, `Max` only if `Min` is less. `T` 1: per second. `Time`: within so many seconds, by the curve `C` 0 even, 1 cosine, 2 square, 3 square from the end, 4 bouncing (`CvM` how much) |
| `Name.` | 2924 | 232 | 150 | Sends the target the cause `Name` with `Name` |
| `SpawnParticle` | 1237 | 421 | 1605 | See "How effects start" |
| `Turn off` | 1590 | 2 | 0 | Its path, spin and counters stop; gives `Turned off` |
| `Remove` | 1364 | 164 | 1 | The target ends and is removed |
| `Turn on` | 1419 | 3 | 0 | The opposite; gives `Turned on` |
| `Hist` | 1100 | 158 | 1 | Saved game: item `HstF`, `Itm`; `Fnc` 0 set to `Val`, 1 add, 2 set back (all, without an item); `F` 1 without the cause `History`, 2 only tell this level |
| `Unhide` | 1212 | 10 | 0 | The opposite |
| `Hide` | 1195 | 22 | 0 | It is neither moved nor drawn nor solid; `T` seconds, 0 for ever |
| `CoCh` | 1008 | 67 | 0 | Connects channels of the source with those of the target (`MachineConnection`): the formula reads `ChA` times `A` and `ChB` times `B`, and changes `TaCh` + 1 within `Min` and `Max` for `T` seconds; `App` 1 sets it, otherwise it is added; `AE`, `BE` and `CE` tell which of the shapes `E1` to `E3` change `A`, `B` and their sum. See "Machines and paths" |
| `Controller` | 891 | 15 | 0 | Who controls it: `TAct` 0 and 1 player `CNum`, 2 nobody, 3 as before, 4 and 5 controllers off and on, 6 and 7 not in use, in use; `PAct` |
| `Set` | 815 | 59 | 23 | Settings of the object: bits `On` and `Off`, as `A_SON`, `A_SOFF`: 64 drawn, 128 solid, 16384 never updated: it and its animation stand still. On Vexx also 8192 protected and 262144 is a target of creatures |
| `Focus.` | 683 | 6 | 0 | Menu: `A` 0 choose the target, 1 nothing, 2 to 5 go to a neighbor; `F` 2 around the edge, 4 one for each controller `CN` |
| `Change mode` | 609 | 48 | 19 | It does `New`, if it now does `Old` or `Old` is empty; `New` empty: the usual one. `SpTa` 2 for the player. `UseP`: what the object does that moves it, or `DefM` |
| `CounterE` | 643 | 21 | 0 | Counter `N` (0 all): `A` 0 set to `V`, 1 add, 2 between 0 and 1, 3 hold, 4 let go, 5 to 9 write it to channel 1 to 5 of the calculator, 10 to 14 read it from there. The original adds 1 to `A` when it reads the file, so its code has the numbers 1 to 15 |
| `MachConn` | 559 | 57 | 12 | `A` 0 fixes the target to the source at the hot points `Shp` and `Thp` (`F` 1: with its turn), 1 takes it off |
| `Timer` | 520 | 31 | 2 | `T` seconds: `A` 0 set, 1 stop, 2 longer, 3 shorter, 4 at least, 5 at most |
| `Turn invisible` | 541 | 7 | 0 | Not drawn |
| `Camera` | 500 | 33 | 4 | `Do` bits: 1 follow the target, 2 no longer, 4 distances `FR1` to `FR4`, 32 look at it, 64 no longer; `Wt`, `Pri` weight and priority; the others angles, field of view and times |
| `SpawnActor` | 191 | 189 | 31 | Makes an object of the type `Actor`, called `Name`. `PKind` offset 0 in the world, 1 with the source, 2 is the place itself; `RKind` turn 0 with the source, 1 and 3 with the target, 2 alone; `VKind`, `VX`.. first speed; `F` 1 at the contact, 2 with the turn of the surface |
| `Move` | 375 | 23 | 0 | `M` who and where to, `X`, `Y`, `Z`, `HP` hot point; at once, or in `T` seconds or with the speed `S` |
| `Level` | 331 | 58 | 0 | `Do` bits: 1 go to level `LN` at the entry `EN`, 0x80 the same and leave all levels, 0x10 lay the level over this one (menus), 2 and 4 remember a level or this one for later, 0x40 load in the background, 0x8000 point to a level, 0x10000 clean up, others; `F` 1 saves |
| `Wdgt.` | 345 | 10 | 0 | A part of a menu: text, size, font, colors, picture |
| `Path` | 305 | 0 | 0 | `Do` bit 2: the path `New`; other bits: stop, go, turn around, or go to the point `Node` (from 1, -1 the last); all in `path_follower.hpp` |
| `Screen shake` | 237 | 18 | 44 | `Time`, `InTime`, `OutTime`, `Magnitude`, `Freq`, kinds and directions; to `EdgeMagnitude` at `Radius` around the source, 0 everywhere |
| `Screen flash` | 273 | 23 | 1 | `Red`, `Green`, `Blue`, `Alpha` for `Time`, with `FadeInTime`, `FadeOutTime`, within `Radius` (0 everywhere) |
| `jhud` | 281 | 6 | 0 | The display: `A` bits 1 black bars for a scene (`BM` which), 2 without them, 4 the counters leave. **Open:** higher bits |
| `DiscCh` | 238 | 29 | 0 | Ends such connections: `Co` bits 1 from the source to the target, 2 the other way, 4 all to the target (also for 0), 8 all from the target; `Ch` the channel, 0 all |
| `MergeRegion` | 227 | 0 | 0 | The target becomes a part of the region of the source (`region.cpp`): `Type` 0 added, 1 a hole |
| `Rumble` | 132 | 25 | 46 | `Time`, `Ints` strength, `Rad`, `EMlt` part at the edge; `Who` 0 all near, 1 the source, 2 the last button. The motor is only on or off, so a weak one has pauses (`rumble.hpp`). **Open:** those of creatures and particles, and weaker in slow time. Felt by nobody yet: no controller was there |
| `Turn visible` | 193 | 3 | 0 | Drawn again |
| `Turn off collision` | 167 | 15 | 0 | Not solid |
| `MorphExpr` | 5 | 2 | 164 | Facial expression `N` of Vexx, with the strength `M`; `A`, `S`, `R`: it comes, stays and goes, in pictures of the expression |
| `jmsg` | 112 | 41 | 0 | A message for the player: the text itself or its number (`W_Tmf`, `W_Tmn`). **Inferred:** `vm_t` is the text, `T` the seconds |
| `Calc.` | 85 | 64 | 0 | Runs the formula `F` with a history item, a counter `co` or a channel `ch` as `x`; the results stay in the calculator of the level. Formulas know `m1` to `m10`, `min`, `max`, `%`, comparisons, `and`, `or`, and commas |
| `jatd` | 0 | 0 | 126 | The damage of an attack of Vexx, at the hot point of the event: `D`, `Radi`, `cType`, `Type`. **Open:** the parameters |
| `Turn` | 96 | 16 | 0 | The same for turns. The direction is looked up once, when the turn begins; only `K` 2 follows its target |
| `Finger` | 99 | 11 | 1 | `K` 0: the source points to the target, or the other way round with `F` 1; 1 to 5: the level does. `N`, `L`: an object of another level |
| `Hey` | 65 | 12 | 15 | Calls the code of the target with the word `M` and the number `V`; `K` 1: about the object that the source points to. In the port only [Rex](creatures.md) listens |
| `Damage` | 21 | 26 | 42 | `Damage` of the kinds `Kind`; `Who` 7 the target, 6 the source, 3 to 5 the other one of the collision, else all of `Types` in `Radius`, down to `EdgeDamage` |
| `PostWW` | 86 | 2 | 0 | The picture under water: `A` bits 1 start, 2 stop; `C` the colour, red in the lowest byte. `rs` and `ws` change nothing, see [swimming.md](swimming.md) |
| `Turn on collision` | 79 | 6 | 0 | Solid again |
| `jcrespawn.` | 0 | 82 | 0 | A creature begins again, as another type if `R` names one: see [creatures.md](creatures.md), "Day and night" |
| `Hold` | 72 | 1 | 0 | It does not go to other places for `P1F` seconds, below 0 until `Release`. The setting `Hold` does the same from the start. Until then `ChCh` does not change its place or its angles either (`CActor::SetMovementTowards`, `TurnTo`) |
| `LtngTrig` | 36 | 26 | 3 | Lightning from the source to the target, hot points `ShpN`, `ThpN`; `pfn` particle of its trail; `TurnOn` 0 ends it |
| `Release` | 55 | 1 | 0 | It is let go |
| `jscase` | 49 | 3 | 0 | A special case of the code: number `sc`, `a` to `d`. 10 hides and 11 shows all objects with a depth from `a` to `b`; 13 and 14 let levels wait in memory. 0, 3, 4 and 7 to 9 choose a world and a heart, see [hub.md](hub.md) |
| `TimeWarp` | 50 | 0 | 0 | Changes how fast time runs in the level: for `D` real seconds (below 0: until the next event, 0: as usual) with the speed `O`. `C` is the speed for the cameras. Texts, countdowns and the display keep the real time |
| `Reset` | 41 | 6 | 0 | The target is as at the start, but events that wait still happen |
| `RegSrng` | 46 | 0 | 0 | The object becomes a plank of a hanging bridge, the target (`Spring Manager`): `Id` its place in the row, `Mass` (0: fixed, -1: as the bridge says), `Damping`. See `src/game/rope_bridge.cpp` |
| `PostRB` | 42 | 12 | 0 | The picture turns blurred and coloured, while a shattersphere tells something: `A` bits 1 start, 2 stop; `C` the colour |
| `ParR` | 7 | 35 | 0 | `A` 0: ends the effects of the target as if it were removed |
| `MemU.` | 39 | 0 | 0 | Memory card: `A` what to do |
| `Force impulse` | 32 | 4 | 1 | Pushes all of `Types` in `Rad` away from the source, or with `FrcX`, `FrcY`, `FrcZ` |
| `jcntdwn.` | 29 | 5 | 0 | A countdown on the screen, see [hud.md](hud.md): `A` bits 1 start (also without `A`), 2 begin again, 4 more time, 8 end, 16 end all, 32 pause, 64 go on, 128 save the time. `N` name, `T` seconds, `K` 1 counts up, `D` and `DP` digits, `F` 1 minutes, 2 zeros in front |
| `jnote` | 0 | 0 | 32 | While Vexx climbs: 1 his left hand moves now, 2 his right one. 4 and 8 set marks that nothing reads |
| `jfeat` | 27 | 2 | 0 | `A` bits: 1 the fight camera on, 2 off (no level uses these two), 4 small movements while standing still on, 8 off |
| `Group.` | 27 | 0 | 0 | A part of the level (fragment) `G`: bits of `A`: 5 move, 10 not, 17 draw, 34 not, 128 unload |
| `VidStr.` | 26 | 0 | 0 | Film `VN`: `A` 0 play, 1 stop |
| `HistCopy` | 24 | 0 | 0 | Copies items `S1` to `S2` of `Sf` to `Tf`, from `T1` on |
| `Snd` | 20 | 0 | 0 | Volume `V` of the kinds of sounds `C` (bits) |
| `Mesh` | 14 | 0 | 0 | Another model: `Fi`. All 14 are for Vexx: stone, and as usual again |
| `InstV.` | 3 | 9 | 0 | Sets the number of `lc_iv`. **Inferred** |
| `Stop timer` | 10 | 0 | 0 | The timer ends without a cause |
| `RmblAD` | 6 | 3 | 0 | `Actn` 0 on, 1 off (only in the options, value 17 of `Options.hst`), 2 ends it, 3 pause, 4 goes on |
| `jlvl` | 4 | 2 | 0 | `A`: 1 all levels but the hub begin anew, 2 and 4 automatic portals off and on, 8 all levels but the hub leave the memory. Files only have 1 |
| `XBOX:DASH` | 6 | 0 | 0 | Only for the Xbox. **Inferred** |
| `KeySeq.` | 5 | 0 | 0 | Buttons for a lock, `S`. `A` bits: 1 add, 2 forget all, 4 these; 8, 16, 32 the same for what opens it |
| `PostMB` | 4 | 1 | 0 | Picture effect: traces of all that moves. `al`: how strong the last picture stays in the next one |
| `Vel.` | 2 | 0 | 3 | Gives a speed `S` to a place |
| `jcnstr` | 4 | 0 | 0 | What Vexx is allowed to do: `A` allows, `D` forbids. Bit 0: everything that the other one does not name. Bit 1 jump, 2 attack, 3 uppercut, 8 crouch, 14 claws |
| `jimpulse` | 0 | 0 | 4 | Pushes the source forward, `I` how much |
| `jtimer` | 1 | 3 | 0 | The time under water, or a second timer of Vexx: as `Timer`, and 6 pause, 7 go on |
| `Language.` | 4 | 0 | 0 | Changes the language to `L` |
| `Mat` | 0 | 4 | 0 | Material `MN`: `A` 1 `Al` visible, 2 picture `fn` |
| `SndMode` | 4 | 0 | 0 | `M` 0 mono, 1 stereo, 2 surround |
| `Unspecified.` | 4 | 0 | 0 | Not known to the game; ignored |
| `WidText.` | 4 | 0 | 0 | Words that replace others in a text |
| `PostSH` | 3 | 0 | 0 | Picture effect: a hole that sucks everything in. It draws nothing on the GameCube (`SuckHoleFullscreenEffect::Display`), nor in the port |
| `tod.` | 3 | 0 | 0 | Sets the time of day. **Inferred** |
| `Display message` | 2 | 0 | 0 | A line of `text` for `time` seconds at `scrx`, `scry` (parts of the screen); `horz`, `vert`: 0 its middle is there, 1 it begins, 2 it ends; `scale` |
| `jacl` | 1 | 1 | 0 | Vexx cannot be steered in the air for `Time` seconds |
| `jcmd` | 1 | 0 | 0 | A command to Vexx: walk to `X`, `Y`, `Z` and so on. **Inferred** |
| `jlspawn` | 0 | 1 | 0 | Remembers the heart for 100 shards, which Vexx has just made: it lies there again at his next visit, if he did not take it |
| `PlayPG` | 1 | 0 | 0 | `A` 0 plays, 1 stops the performance `Name` |
| `Shadow` | 1 | 0 | 0 | Limits of the shadows |

## Small movements while he stands

If Vexx stands still for 10 to 15 seconds, he looks around, scratches his ear, or is startled (`BeginIdleTwitchAnim` in `PlayerObject.cpp`; `Vexx::Twitch` in the
port). In half of the cases, the movement is one of the world he is in (`game.hst` 52, worlds 1 to 6), otherwise one of five for everywhere. `jfeat` switches them
on and off. The links of `admin` do the same when a scene shows its bars and removes them, so the port does it with the bars. Not compared with the running original.

## Blows on objects, and slow time

Vexx's blows are balls that go from one point to another, and reach objects as they reach creatures. An object feels them if it or its type has the cause
`JHit`, and if it is solid. `Atta` has one bit for each kind of attack, the first for `Slash1` (see `AttackKind`): 111 are all slashes, the uppercut and the
kicks, and 128 is the ground blast. `Kind` has bits as well: 1 it can be damaged, 2 it cannot, 8 it is no creature, 32 nothing blocked the blow
(`PlayerAttack.cpp`). The floor above the catacombs asks for 2. Each attack counts once for each object. Shatterspheres, lids, windows and buttons work this way.

A blow that rests, like the ground blast, hits everything that its ball reaches, from any side (`CPlayerAttack::ApplyPlayerAttack`); the port has
`SolidWorld::Overlaps` for it. Before, it found no object at all, and the crystals around the jars in the six Escher rooms did not break.

**Regions that push** (`CRegion::ApplyTo`, in the port `src/game/region_push.*`): 192 regions in 22 levels. Each has up to six fields: straight on
(`linear`), towards its middle (`point`), towards an axis (`axial`) or the plane across it (`planar`), around an axis (`circular`), and along a path
(`path`). The number of a field says what it does: 1 a force of 100 newtons for each unit, 2 the same times the drag, 3 a movement in metres a second
that does not change his speed, 4 his whole speed. `ramp` makes it stronger with the distance. A field that is relative follows the axes of the region.

- The original does not turn the results of `point` and `axial` back into the axes of the level. The port does the same.
- A region with a current keeps its place; its path is only the way of the current. A region that was merged into another does nothing itself.
- He leaves the ground only if the push is stronger than his weight. While he holds on to something, nothing pushes him.
- Fields can also change the gravity, but no level uses that, so the port leaves it out. Creatures and loose objects are not pushed yet.
- Tried: the updrafts of `piano_interior`, `castle_interior` and `world6`, the wind of `world6` and `windmill_inside`, the currents of `ac1`, `ac3`,
  `h2o_sculpture`, `pyramid_below` and `inside_volcano`, and the edge of `dragonsreach` that pushes him back. Not compared with a running original.

**Regions and other objects:** `Entered` and `Exited` can ask for an object by its name (`N`), its type (`S`) or its kinds (`Types`). The port watches only the
objects that a link asks for (`LevelLinks::FindVisits`), and tests the place of the object, as `CActor::CheckRegions` does. Causes that ask for nobody hear only Vexx and the camera.
Only objects with the setting 32 (`A_SON`, or `Density` above 0, or the Mummy) are noticed (`entersRegions`). The keystone in `podling_garden` has it, its two invisible
helpers have not: before the port read it, the keystone fell three times as far as it should.

**The football in Timberdale** is a creature of the plain kind with a model (`src/game/kicked_balls.cpp`). Vexx's blows give it their speeds, and it rolls like a snowball.
Kicks were tried from two sides; the way to the goal was not played, but a ball that was put in front of the net goes in and shows the heart (number 6).
**Decision:** how his body pushes it, and that it turns as it rolls, are the port's own.

**Levels on top of others** (`Level` with `Do` 16): the original keeps the outer level in memory and opens the interior on top. The port goes there as through
a door. Used by the three towers of world 4, the ways out of the Escher rooms, and the last scene in the hub with 26 hearts. Not a door: what lies over the game
(`huds`, `frontend`), a level that opens itself (the hub), and what the portals of world 5 only prepare (`F` with 0x100 or 0x40).

- `PostRB`: the finished picture is drawn eight times, turned by -3 to 2.25 degrees, each with an opacity of a quarter (`RadialBlurFullscreenEffectPS2.cpp`; the port's code
  is in `src/video/picture_effects.cpp`). `PostMB`: the last picture is drawn over the new one, and both together are the next last one. The original does it
  once a frame; the port makes it as strong at each frame rate.
- `Damaged` and `Died`: also for objects that are not creatures, if they have `health` and a link for one of the two. Each blow of Vexx takes its damage from it. Seen:
  the four ropes in Rib City; after each one a block comes down, and the four are a staircase. Fire and
  creatures do not damage objects yet, and the smallest damage that counts (`mindamage`) is not read.
- The two targets (`DummyEnemy.atr`) in `ac3` are the eyes of the stone statue. They cannot be seen: they are creatures of the plain kind `Creature`
  without a model, with health 1 and a ball with a radius of 1 m. The first blow on each lights the eye. After both, the mouth shows the wraith heart
  of the statue (number 26). The port has them in `src/game/blow_targets.cpp`. Seen, with Vexx put in front of the eyes; the way up was not
  tried. **Decision:** a target feels nothing more when its health is gone. The original would tell its links about more blows, until it is
  removed, and one eye could count twice. That Vexx bounces off such an invisible creature is missing.
- `TimeWarp`: shatterspheres slow the level down to a tenth while they tell something. In the original each object has its kind of time: the usual, that
  of the cameras (`Camera.cpp`), or the real one (`VexxTextMessage.cpp`, `GameHUD.cpp`, `CountdownDisplay.cpp`). TODO: the camera behind Vexx still has the
  usual one here.

Nothing of this was compared with the running original.

## Running through doors

The mode `fake_run` is only an animation: links give Vexx a speed backwards of -4 or -5 on channel 24, and the mode `idle` 1 to 2 seconds later.
The port does not let the stick steer him then, and stops him after 2.5 seconds if no link does. That limit is a decision of the port: in the first
level, somebody who walks through a door before it lets him in is told to run again in the next room, where nothing would stop him.

The angle that links give Vexx is the one of other objects: at 0 he looks towards smaller z, as at the start of a level.

## Things that hurt Vexx, and the end of the game

The settings `ad_...` make an object hurt those who touch it: 47 levels have flames, steam, spikes, presses and boxes below the level.
The rules come from `DamageBehaviour.cpp`, and `HandleDamage`, `SetupFireBounce` and `DeathAdvance` in `PlayerObject.cpp`. The port has them in
`level_harms.cpp` and `vexx_hurts.cpp`. Nothing of this has been compared with the running original.

- `ad_ty` are the kinds of objects that it hurts (8 is Vexx), `ad_td` the damage while they touch it, `ad_ed` the damage when they come into a region,
  `ad_ti` 1 makes `ad_td` a damage per second, and `ad_rt` is the pause in seconds. Damage below 0 heals. The port hurts only Vexx: some of
  these things hurt creatures too (`ad_ty` 32 and 40).
- `ad_dk` is the kind: 0 he flinches, 2 a press that always kills, 6 lava and 7 fire set him on fire, 8 and 9 the depth below a level, 10 a shock.
  1, 3, 4 and 5 (squashed, frozen, drowned, quicksand) only hurt here, and he dies as always. Presses and falls also hurt just after a hit.
- **Balls of fire** (`small_fireball_collision`: 47 in Dragonreach, the compass, the volcano and the catacombs) have no model, only a ball in `cols`. Vexx
  touches them with the three balls of his body, as he touches pickups (`AddTouchedBalls`). They also explode. One of each other kind with `ad_...`
  was tried in the running port.: those that are there from the start have a surface, and hurt. The strips of the fourth sundial have no faces, so only the arm between them hurts.
- **Boulders** fall down the two climbing walls of Timberdale (#751 and #755), one each 3 seconds while he is near. Vexx touches them in the same way. A region below removes
  what has the name `FallingBoulder`, which the event `SpawnActor` gives them.
- **Things that fly at him** (`tracking_fireball` in `catacombs` and `sundial`, `iceball` in `shaft`) come from the event `SpawnActor` and follow him with the event `Move`. Bit 1 of
  its setting `f` means that solid things stop them (`SetMovementTowards`). Fire costs 2 health. Ice closes around him: the event `Set` takes away his updates for a second
  (`Play::Freeze`), then the cube bursts and costs 1.
- **The balls of the ghost ship** fall, and their links let them roll inwards when they touch the ground. What an event makes hits the ground if its setting `collides` has bit 2;
  with this bit only in `touches` it hears of it and goes on, as the asteroids in the first scene of Timberdale do. They break into 8 pieces.
- **The event `Damage`** for Vexx works from all objects now. Only that of creatures has a reach.
- **Before the camera**: rain after water, specks and light under water, snow in `world6` and sand in `daggercrag` and `dragonsreach` are objects whose target is the camera. The
  port moves them with it (`FollowCamera`). The sand is very faint: its file has an opacity of 0.05. In Timberdale two of the four regions for drops are of the kind
  `ComplexRegion`, which the port does not know yet.
- **Where `Move` goes**: to the middle of Vexx, not to his soles. Kind 1 is the place where the target was at first.
- **Fire** throws him up at a speed of 13 in a direction left to chance. TODO: the stick should steer him a little then.
- **Falls**: the camera stays at the height where he began to die, and he gets smaller below it. After 1 second the picture gets black within 2 seconds, and
  then the level begins again (`DeathAdvance`). After every other death this happens when his animation is over. Not after the last life.
- **The last life**: he stays where he died, and the level `huds/gameover` opens over the picture. After 9 seconds it clears what was reached, but not the
  saved games, and then the first screens of the game come. In the original, the links of Vexx open it 4 seconds after his death; the port does it at once.

## Platforms, pushes and the shaking picture

These rules come from `PlatformBehaviour.cpp`, `ScreenShake.cpp` and `scene_particles_link_events_suite.cpp` of the original. The port has them in
`platform.cpp`, `level_platforms.cpp` and `screen_shake.cpp`. Nothing of this has been compared with the running original.

- **Sinking.** `sagtype` 1 sinks evenly, 2 faster and faster; `maxsag` is the depth, `sagtime` the time for it. `sagmass` is the weight for the whole
  depth, 0 any weight; Vexx weighs 25. With `oversag` it sinks deeper first and comes back a little. It returns after `sagrd` seconds
  in the time `sagrt`; without `sagrt` it stays down. With `sagmins` it only sinks when he lands at least so fast.
- **Steam vents and other bouncers** are such plates. The cause `Platform` with `C` 1 comes when it is all the way down, and its links are
  `Screen shake`, `Force impulse` (23 to 25 upwards) and the mode `nudged_intentional`, in which the jump button changes nothing about his height.
  He flies up about 11 units.
- **Answers.** `embarks` is what it does when somebody steps on it: 1 starts on its path, 2 stops, 3 falls down, 4 comes back. `disembarks` when he leaves:
  1 stops, 2 starts, 3 goes back to the start, 4 falls down, 5 comes back. `embarkdelay` and `disembarkdelay` are the seconds before that. It does not
  come back while Vexx is in its place; then it tries again each 0.1 seconds. In the port, only the middle of
  its lower side feels the ground, and it lies still there.
- **Tilting.** Seesaws, tipping stones, the gondolas of the ferris wheel and rolling logs turn under his weight: `CAngularPhysics` in `AngularPhysics.cpp`,
  its use in `CActor`, and `ResolveCollisionToSpinningObject` for his landing, which turns them more the faster he falls. For each axis (`x`, `y`, `z`): `spini` is how hard it is
  to turn (0: not at all), `spinmaxs` its highest speed, `spinft` the friction, `spinst` the spring that pulls it back, `spinmin` and `spinmax` the
  ends, and `spince` how much it bounces there. In `tilting.cpp`. 12 of them were tried in ten levels. The settings `TipType` of the platforms do something similar, but no
  level uses them. TODO: he does not turn anything by running against its side (the bridge #1029 in Timberdale), and only his weight counts.
- **Shoves.** What moves against Vexx takes him along (`GetShoved`, and the end of `AdvanceBase` in `actor_collision_response.cpp`). He slides along walls and
  goes up steps. If he gets less than 80 % of the way, and the object has the bit 2048 in `a_son`, it crushes him, which always kills. 19 objects
  in 10 levels have it: two blocks in Dragonreach, and smashers in the mechhead, the waterhead, the piano, both minarets and others. Only the
  block in Dragonreach was tried in the running port. In `LevelReactions::ShoveVexx` and `Vexx::Shove`. TODO: creatures are not shoved.
- **Shaking** moves the point at which the camera looks, to the side (bit 1 of `ShakeDirections`) and up (bit 2). `ShakeType` 1 goes round, 0 to
  and fro between limits that are left to chance. It gets weaker until `Time` is over. `InTime` and `OutTime` do nothing in the original either.
- **Held** (`Hold`): Vexx stays exactly at his place, also when he swims. Before, he drifted on, and at the door under water of the first level he
  came into the next box too early: the scene of the door was cut off, and its camera stayed on for the rest of the level.

## In the port

- **`src/files/links.hpp`** reads the links of an object or type. Unknown names are kept and counted, never an error.
- **`src/game/link_runner.hpp`**: one `LinkRunner` for each object decides which links happen, and when. The game tells it the causes
  (`Handle`, `Advance`, `AdvanceAnimation`) and gets the events (`LinkHost::Happen`). Delay, repeats, chance and mode are already
  done then. The runner stops endless circles of events, which the original does not.
- **`src/game/level_effects.hpp`**: `LinkedLevel` has the objects of a level with links and hot points. `SetupEffects` lists the
  effects of its `Setup` links, `MakeEffects` those of one event of a `LinkRunner`, and `PlaceEffect` tells where they are.
- `vexxed-files <disc> effects [part of a level's name]` shows them: in 107 levels 797 effects at the start, 123 different ones. 105 have conditions
  (99 a value of the saved game), 148 are on a bone, 72 belong to an object that is not shown at first, and 17 repeat.

- **`src/game/level_links.hpp`**: `LevelLinks` has a runner for each object with links and knows what the objects are like now. It
  draws and plays nothing: `LevelLinks::Output` gets what is to be done. Objects with nothing to do cost no time.
- **`src/video/level_reactions.hpp`** carries it out with the models, characters, solid objects and effects, and finds what Vexx
  touches. **`src/audio/level_sounds.hpp`** plays the sounds; see also `sound.md`.

### What the port runs

| | |
|---|---|
| Causes | `Setup`, `Level.` (not 64 and 128), `UpSt` 1 (once), `Time`, `Entered`, `Exited`, `Collided`, `Embarked by`, `Disembarked by`, `Name`, `Timer expired`, `Counter`, `History`, `Todr`, `Tod`, `Sound`, `ModeChange`, `Turned on`, `Turned off`, `Was reset`, `PathArrive`, `PathDepart`, `Held`, `Released`, `CoBu`, `Vmsg` |
| Regions | Box, sphere, cylinder, and `MergeRegion` with parts and holes |
| Events | `SpawnParticle`, `Play sound`, `Name.`, `Hide`, `Unhide`, `Turn visible`, `Turn invisible`, `Turn on collision` and off, `Set` (64 drawn, 128 solid), `Turn on`, `Turn off`, `Remove`, `Reset`, `Change mode`, `ChCh` (place, angles, spin, size, opacity), `CounterE`, `Timer`, `Stop timer`, `Hist`, `InstV.`, `MergeRegion`, `Level` (`Do` 1 and 0x80), `Screen flash`, `Path`, `CoCh`, `DiscCh`, `MachConn` (without rods), `Move`, `Turn`, `Hold`, `Release`, and those of [scenes](scenes.md): `Camera`, `jmsg`, `jhud`, `Controller` |
| Conditions | History, counter, channel (`lc_ch`), mode, time of day, value of the instance |

All others are ignored. Rules that were found on the way:

- **`Level.`** bits (`jinxed_level.cpp`, `jinxed_game.cpp`): 64 it is loaded, 128 it waits in the background, 512 Vexx is there, 1024
  the camera is there, 2048 another level is on top. A rift: 8 Vexx has left through it, 16 the camera, 32 both; 1, 2 and 4 the same in the level where
  he comes out.
- **A region** looks at one point, the position of Vexx. He first leaves the old ones and then enters the new ones. A region that is hidden
  or off does not notice him; when it comes back, he enters it again.
- **Doors.** A door is usually an invisible box: `Entered` starts a `Screen flash` that turns the picture black, and half a second later
  `Level`. `EN` is the name of an object in the new level, nearly always a `jinxstartpoint`: Vexx gets its place and angle
  (`CPlayerObject::Setup`). If there is none with this name, he starts where he stands in the level. Then the picture comes out of
  the dark within a second (`CJinxedLevel::Setup`). The port always uses black there; the original takes the colour of the level's
  deity. On 2026-12-25, 123 pairs of level and entrance were tried: 106 open and Vexx stays there; 15 are menus and movies
  without Vexx, and 2 levels (`upper_island` and a legal screen) are not on the disc. The port then keeps him where he is.
- **What happened before** goes along to the next level: `LevelLinks::Saved`. Everything else of a level starts anew when he comes back.
  **Open:** the original can keep a level in memory (`Do` 0x40 and 0x400), and then its objects may still be as he left them.
- **`Screen flash`** (`screen_flash.cpp`): `FadeInTime`, `Time` at full strength, `FadeOutTime`. With a `Radius` it is weaker the farther
  the camera is away. **Inferred:** that the colour is mixed in the normal way.
- **The ground that moves takes Vexx along**, also when it turns: `Play::Carry`. **Inferred:** the original's code for this was not read.

### Machines and paths

`path_follower.cpp`, `machine_connection.cpp` and `machine_parts.hpp` of the decompiled code; in the port `src/files/paths.hpp`,
`src/game/path_follower.hpp`, `machine_formula.hpp` and `level_machines.cpp`.

- **Paths** are in the `.ati` of a level: 446, and 422 objects name theirs with `PathId`. A path has points with a time to get there and a
  time to wait. The curve between them is that of Kochanek and Bartels, with tension, bias and continuity. It goes once, around, or there
  and back. If `StartAtClosestNode` is not 0 the object jumps onto the path, otherwise the path begins where the object stands.
  An object that is off at the start (`TurnOn` 0) stands still. A `Path` event can send it on its way all the same: whether it is on counts only
  when it is turned on or off, which starts and stops the path. The lifts of hearts 57 and 65 work so.
- **A connection** (`CoCh`) reads one or two channels of the source each frame, calculates `A` · first + `B` · second, shapes this, and sets the
  channel of the target or adds to it. So a wheel turns another one, or a clock moves a platform up and down.
- **Sensors** measure where Vexx is, from 0 to 1: `src/game/sensors.hpp`. They wait until a link turns them on. `ProximityMonitor` (85) says how near he is to its
  middle (its scale is the width; `MinRadius`, `IgnoreHeightDelta`, `Invert`), and a connection reads that as channel 45. 78 of them make a wraith heart beat faster:
  0.8 times as fast as usual far away, and up to 5 times next to it (`TaCh` 16, the speed of the animation). `LineMonitor` (14) says how far he has come along its z axis,
  and tells it the `CameraPath` that its own links turn on, see [scenes](scenes.md). Objects that look the same share one animation, so the one that is changed the most
  decides for all. Creatures have animations of their own, which `TaCh` 16 does not change yet.
- **Fixed objects** (`MachConn`) keep their place and turn beside the other one. Chains of them move together. With `Shp` (a hot point of the other) and `Thp` (its own),
  type 0 puts both points together, also on a moving bone, and keeps the turn that they had to each other (`ConnectMachineParts`).
- `SPINX`, `SPINY` and `SPINZ` of an object are the seconds of one turn around that axis: the wheel of the clock turns by them.
- The original adds the values once a frame. The port takes this as 60 frames a second and scales them by the time, so that machines run
  equally fast with 30, 60 or 144 frames; changes of places and angles are used as they are.
- **The camera goes with the ground that carries Vexx**, or with what he holds on to (`FollowCamera::Carry`), as in `ManageCamera` of
  `PlayerObject.cpp`. The original does it gradually, the port at once: otherwise it was under the floor of the fast lift in the windmill.
- **Levels say how far and how high the camera stands** (`Camera` with 4 and 8). The four distances `FR1` to `FR4` are for his ways to move, usually 3.2, 4, 4 and 6;
  -1 means the usual one. 17 levels do it. 0x4000 lets it stand where it is, 0x8000 moves it again, and 0x10000 keeps it behind him with the values `fv3...`, 0x20000
  ends that. `Do` 0x200 (`AYO`) is used by no level. Seen in twelve places; one of them, `castle_interior`, did not change, because Vexx stood outside of the region.
- **The fight camera** is on from the start (`ManageBattleCam`): with an enemy within 11.5 units in each direction, the camera goes 1.5 units farther away.
- On 2026-12-25 all 107 levels ran for a minute: 75 have moving objects, about 1,700 in all, none got lost, and the slowest level (`tower_3`) needs 0.03 ms a
  frame. **Not compared** side by side with the running original.

### Uncertain

- What Vexx touches is **inferred** from his three balls, moved a little down, ahead, up and along his way. The original tells it of each
  hit while he moves. So a touch that lasts less than a frame can be missed.
- The mode in which a character begins is that of the first animation that is shown (idle, patrol or the first one).
- Without `--saves` and without menus every history item begins with 0 when the program starts, see [menus](menus.md).
- Yabu's falling fire hurts where its balls are, with the same settings (`TakePickups`).
- Only Vexx is a cause. Other characters do not walk, so they never enter a region or press a button.
- `Play sound`: a paused sound starts anew. Changes of pitch work (`Pip` in cents, `Pit` 1: not added to what it was; 105 sounds). Changes of side, silencing an object (nobody uses these two), `V=` (nearly always 0), and the material at the contact
  are ignored, and so are pieces of music, because the port chooses the music of the level itself.

### Rods of machines

`MachConn` with `Type` 3 hangs a rod on a pin of a wheel, 4 lets the rod turn another wheel, and 5 lets it push a piston along the Y axis of the piston. Two machines have them: the engine
in the mechanical head (`mechhead_interior`: a crankshaft, ten rods, seven other wheels and three pistons) and the rollers of the elevator in the city of ribs. In the port: `src/game/machine_rods.cpp`.

The crankshaft lies on its side, and showed a mistake: what is solid, or has `RelRot`, turns around its own axes (`CActor::Turn`). The port added the spin to the angles, which is only the
same for what stands upright.

### Boulders that bounce along a path

Two burning boulders in Timberdale have `SlidesOnPath` and `FreePathY`. The path only says where they go over the ground, at `PathPush` (8) metres per second. They fall and bounce on
their own, so a boulder that rolls over an edge drops into the depth. At the end of the path, or when they reach the water, they begin again (`PathSlideWarpsBack`).
In the port: `LevelLinks::SlideAlongPath` in `src/game/kicked_balls.cpp`, after `AdvanceMovementAlongSlidingPath` in `PathFollower.cpp`.
The port lets them land without a bounce on the first floor that they drop onto, so that the first one in Timberdale comes down on its ramp as
in the game. From then on they bounce. Why the original does so is not known: its code, as far as it is read, would bounce there too.

### Missing

- Channels for sounds, lights, fog, speeds and the stick, and machines that hold or move Vexx himself.
- **Objects without a collision ball that links move** go through walls. Those with one (`hitRadius`), such as the schools of fish in the towers, stop at walls and hear of it.
- **Sliding along a path in all directions** (`SlidesOnPath` without `FreePathY`): only the bouncers have it, and they have no path.
- **Objects other than Vexx** that make a platform sink or tilt, or are pushed by `Force impulse`.
- **Things that events should make.** The table in `CountSpares` (`src/game/spares.cpp`) lists what `SpawnActor` can make; for all else it does nothing
  (what an event makes is only solid if `SolidSpares` names it). All events of the 74 levels were compared with the files on the disc on 2027-01-01, and all
  of these things are made now, except the rollers in `w4_sundial` and the `box` in `fish_pond`, a region that nothing listens to. Not seen in the running game:
  `whisperdumb`, `monsterleg`, the shadow of Yabu, `souljarred_pickedup`, `blueglow`, `fake_button` and `cylinder_up_ball`.
- **The blocks of the Block Puzzle** are all there. A blow removes a block and makes four pieces. Three fade, and the first stays in the wall, half as
  deep and solid. Whoever lands on the button with 6 m/s or more tells the pieces to make new blocks; the port takes the old ones again.
  The scene `tests/scenes/broken_block` has it from the original. Still different: the port steps onto the low button from the front (about
  0.45 m), where the original slides along its side and Vexx has to jump.
- `ComplexRegion` (6), `SpawnActor` with names, hot points and speeds (what works is in [hud](hud.md)), levels on top of others (menus), cameras, health and hits (`JHit`, `Died`),
  and things that are picked up and carried.

## Things that throw Vexx or carry him

The bouncers with yellow plates work with links alone (`Embarked by`, then `Force impulse` 0.75 seconds later): who runs on is not thrown. Others have settings for it, `CBounceBehaviour` in
`BounceBehaviour.cpp` of Vexx Decompiled. The port has them in `src/game/bounce.hpp` and `src/game/level_bounces.cpp`.

| Object | Level | What it does |
|---|---|---|
| `pillow` (7) | `castle_interior` | adds 30 upwards |
| `drumhead1`, `drumhead2` (3) | `piano_interior` | gives back 1.2 times his speed, at most 20. Three or four jumps on it reach that. Above #138 there is a heart |
| `conveyor1`, `conveyor2`, `midlevelconveyor`, `toplevelconveyor` (5) | `mechhead_interior` | carry him with 3 along x or z |
| `pendulum_test_invisi_ball` (3) | `catacombs` | throws him 30 away and 10 up, on his back |
| rings (6) | `world6\final\level3` | he cannot steer in the air for a second |

- `BounceKind`: 1 moves him, 2 changes his speed, 3 the same by his mass. `BounceAdjustX/Y/Z`: how much of his speed stays. `BounceX/Y/Z`: what comes to it. `BounceRelativeTo`: 0 the axes of
  the level, 1 of the object, 2 of the surface (nothing uses it), 3 and 4 away from the object. A second set of all that has a 2 at the end.
- `BounceNK` 1 is the mode `nudged_intentional`, 2 `nudged_unintentional`. `BounceNP`: so many seconds without control in the air. `Recharge`: seconds until it works again.
- *Decision:* who only stands on a drum is not thrown. In the original the smallest fall might already grow from jump to jump.
- *Decision:* the pendulum uses the mode of a blow that throws him, because its links ask for `knocked_back` a moment later.
- Surfaces in the collision files can have such settings, too. The port does not read them, and whether any level uses them was not looked at.
- Only Vexx is thrown, not creatures.


### What carries what (checked against the original on 31 December 2026)

- **Only what is made to carry does**: an object of kind 256 that is not the level (kind 2), as `CActor::HandleCollisionToActor` asks.
  The port carried him on any solid that moved. Something else that moves under him still lifts or pushes him, but does not take
  him along (`LevelLinks::CarriesVexx`).
- **His feet must stand on it**: the touch is in the lowest 0.4 of the ball of his feet (`CPlayerObject::ShouldBeCarriedBy`), a surface
  with a direction more than 0.6 up. The port took 0.5.
- **A passenger moves with its collision** (`CActor::Move`): a wall in the way keeps Vexx back, and what is left of the way goes along
  the wall (`Play::Carry`). The carrier itself is not in his way. Before, a platform took him into the wall.
- **Loose things ride, too**: what comes down on a carrier in a step is its passenger for that step (`LevelLinks::Roll`), and stays
  one while it lies still.
- **A creature stands on slopes of up to 60 degrees** (`CGroundInfo::m_lowestNormal`, 0.5). The port let it stand up to about 72.
- **The direction of a surface of a stretched object is only turned**, not scaled (`CActor::GetUnscaledWorldDirection`). 18 solids in the
  levels are stretched; the radius of what touches them is divided by their scale along x in both.

Still different: things that have never moved do not fall in the port, so one that stands on a platform from the start is not its
passenger. Creatures on a platform are placed, not moved with their collision. A platform that turns takes Vexx around with it without
looking for walls unless he would end in one. Of the flags of a collision part the port reads only "felt, not solid" and "is the model":
which parts a blow may hit (64) is not read. None of these was seen in play.

## Poses that links give Vexx

`Change mode` for Vexx, counted in the archive texts of 74 levels. `Vexx::Pose` in `src/player/vexx_hurts.cpp` does the new ones.

| Mode | Where | In the port |
|---|---|---|
| `open_doors` | `daggercrag`, `world3_ext` | He pushes a door open, and can move again when the animation is over. Walked in `world3_ext` only: in Dagger Crag a step before the door needs a jump |
| `powerup_finale`, `cinema_crouch` | `endgamefinal` | He holds them until `idle` comes, at most 12 seconds. *Not seen in the game yet*: it takes a won fight against Yabu |
| `land_splat` | Five levels, when he falls in from another one | He lies on the ground for a moment. *Not seen in the game yet* |
| `nudged_intentional` | 15 levels | Nothing by itself: the impulse that comes with it already throws him |
| `walk`, `swan_dive`, `beast_...` | One level each, some of them never shown | `walk` and `swan_dive` are ignored. `beast_...` are the poses at the cannon of `world6` (`Vexx::Sit`) |

*Decision:* an unknown mode changes nothing, so that a forgotten link cannot hold him for ever.

## What links want of Vexx and the port does not do

In the original Vexx is an object like any other: every event does to him what it does to a crate, and every mode of his table can be given to him.
The port lets links do a list of things (`LevelLinks::ApplyToVexx`, `SetVexx` and the mode names in `scene/reactions_part.cpp`). What is not on the
list used to be dropped in silence. Three faults came from that: the mode `idle` (he hung in the air under bars that had turned away), the setting
"is a target" and the protection during his slashes.

Now the game writes one line for each such thing, once: `WARNING: a link wants something of Vexx that the port does not do. ...`
(`LevelLinks::MissingForVexx` for events, settings and channels, `KnowsLinkMode` for modes). `tools/check_levels.py` plays every level and lists
these lines by what is missing; with `--strict` they make it fail. Modes that were decided to do nothing are in `kLeftOut` of
`player/vexx_modes.cpp`, so they do not warn.

When he is hurt, his own links hear the cause `Damaged` (`TellVexxDamage` in `scene/vexx_part.cpp`), with the kind of harm, his health and the
kinds of what hurt him: that starts his sound, the red flash and the rumble.

## Things that Vexx uses

`ActivateNearbyInteractiveActor`: when the button for attacks is pressed while he stands, runs or crouches, the first object with bit 2 of `a_fl` counts that is on, less than 3 away and at
most 45 degrees to the side. It gets the cause `PlUse`, and he does not strike. In the port `LevelLinks::Use`. Only `inside_leviathan` has such objects, four of them:

- The three pirates (#64, #65, #80) answer with one of two texts, and with another one when the chest is open.
- The treasure chest (#92) has a lock, `a_ks` = "A B X" (`KeyLock`). With the right three buttons it opens, and there is a heart in it. With wrong ones the screen is black for 8 seconds, and
  he comes out of the blowhole of the whale at `lower_island`.

The names of the buttons are those of another console: number 0x20, called B in the links, is **X** on the controller of the GameCube, and 0x80, called X, is **B**. The table
`ControllerButtonCauseButtonToJoystickButtonMappings` with the buttons of `s_actions` (jump 0x1000, attack 0x2000) says so. So the solution is A, X, B there, and the space key, X and
Backspace on the keyboard. **Open:** what hint the original gives, and which letters it shows.

## The weight and gravity of one object (checked against the original on 31 December 2026)

A level gives its objects a weight, a gravity, a friction and a bounce of their own (`Mass`, `Gravity`, `Friction`, `Elasticity` in the
entry of the object); they replace those of the type (`CBasicPhysics::ParseProperty`). 2,105 objects of the game have a weight or a
gravity that differs from their type. Most of them are crates, platforms and pickups whose level sets both to 0, so that they stay where
they stand.

- The weight 0 means that nothing moves the thing; a weight below 0 that it has none. Only a thing with a weight falls
  (`CActor::UpdateBasicPhysics`), and a thing that nothing moves does not weigh on what carries it.
- `LinkedLevel::Object::Mass`, `Gravity`, `Friction`, `Elasticity` and `Weight` give the values of one object. Nothing reads those of the
  type directly any more.
- Seen in the running original: the keystones of the Podling garden, with 40 and 1 in their file, have the weight "nothing moves it" and
  the gravity 0, and stay where they are.

A type whose file gives no weight is one that nothing moves, as in the original (`CBasicPhysics::ResetMass`). 1,247 types have none;
six of them have a gravity, which so does nothing.

Every thing with a weight, a gravity and a ball that stops at the level falls in each frame from the start of the level, not only once
something has moved it (`CActor::UpdateBasicPhysics`). So it rides on a carrier that it stands on, and is pressed 0.1 down while it rides
and does not rise. In the levels of the game this concerns eight objects; all others have their weight or gravity set to 0 by their level.

Still different: a moving object whose only shape is its model or a box goes through the level in the original, and can rest on a ball
or box of another object; only its balls stop it at the level (`CActor::FindPartCollisionToActor`). Here such a thing does not fall.

## The flag of a collision shape (checked against the original on 31 December 2026)

`CPartInfo::ParseProperty` turns the number FLAG of a shape into what it does: 8 it stops at the level, 16 it meets other objects, 64
blows hit it. Without any of the bits 1, 2, 8, 16, 32 and 64 it does all of it; with 1 all but stopping at the level; with 2 it only stops
at the level. `LinkedLevel::ShapeFlags` does the same. Of the 238 shapes in the object files, 105 do everything, 35 have the 1, 17 the 2,
34 the 16, 8 the 24 and one the 64.

- The shapes that blows hit (`targets`) are now those with the bit 64. Before, those with the 1 were left out and those with 2, 16 or 24
  were taken.
- The shapes that Vexx touches, of pickups, of Yabu's fire and of things without a surface, are those with the bit 16
  (`CCollisionGeometry::FindClosestBlockingCollisionFromSphere` with the kinds 16). A pickup is taken when one of the three solid balls
  of his body meets one of them (`CActor::HandleCollisionFromActor`; his wide ball for grabbing is not solid and does not count). So a
  health pickup is taken from 2 m around it: its second ball has the flag 1. Before, only its first one of 0.66 m counted. A ring of the
  small game is taken by its ball of 0.99 m, not by the one of 0.21 m that only stops at the level. The second ball of Yabu's big fire
  (flag 64, 1.42 m) is only for blows and no longer hurts by touch.
- What stops a pickup at the level is its first ball with the bit 8.
- Such a touch is told to Vexx (`LevelLinks::IsTouchedByVexx`, `Vexx::Touch`): it ends a loss of air control like any other.
- Not changed: the readers for creatures and for solid shapes (creatures/creature_settings.cpp, video/creature_things.cpp,
  files/level.cpp) keep their own rules. For creatures the first shape is the one for Vexx and the second the one for the level, which
  agrees with the flags 1 and 2 of their files.

A run without a window that counts its frames (`--headless --frames`) steps the game by 1/60 s, like a run that writes a trace, so two such
runs give the same result.
