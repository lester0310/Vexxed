# Facial expressions

25 December 2026. How the original moves the faces, and what the port does. The code is in `src/animation/face.*`; which
expressions belong to an animation is read in `src/files/expression_names.*`, the files themselves in `src/files/expression.*`.
Source files without a folder are those of Vexx Decompiled, in `src/game`.

## Read in the source

- An expression moves vertices **before** the bones do. The normals do not change (`enemies_world_combat_tail.cpp`).
- **Expression of an animation** (`MORPH_FILE` next to `ANIM_FILE`, `actor_type_data.cpp`): it uses the time of the animation, so
  also its speed. Strengths between two pictures are mixed (`morph_evaluate.cpp`).
- **When the animation changes, this expression changes at once.** It is not mixed, although the bones are. Without a file, or
  when it is missing, the face is that of the model at rest (`EvaluateMorphs` in `hud_ui_overlay_suite.cpp`, `mesh.cpp`).
- **Events** at a moment of an animation (`MorphExpr`) start an expression that fades in, stays and fades out in real time, also
  after the animation has changed. Up to 6 at once; if none is free, the event does nothing (`engine_actors_animations.cpp`).
- Strengths below 0.05 count as nothing. Everything for one target adds up, to 1 at most (`morph_targets.cpp`).
- **Vexx blinks at random**: an event starts itself again after 7 seconds, 6.8 more or less, and he blinks 3 seconds after
  that, 3 more or less (`jinx.atr`, `link_event.cpp`).

On the disc, `MORPH_FILE` is almost only used in films and for Darby's messages. While he is played, Vexx's face moves
only through events: 15 of the 26 animations that the port uses have some.

## Different in the port

- An event starts at its exact moment. In the original it starts at 0 and shows one frame later, so it depends on the frame rate.
- The original keeps only 4 targets for a group of vertices. Only 4 pictures, in two films of Vexx, have a fifth. The port shows it.
- While Vexx walks with two animations, the port takes the stronger one. The original takes an animation's own expression from
  the first one, but no animation that he walks with has one.

## Creatures and other characters

The port can blink creatures and show their expressions (`src/scene/creature_looks.cpp`), but no creature in the 74 levels
with a start has an expression, a blink or a `MorphExpr` event, so none of this is ever used. Only the Goo Beast's model has
something to move (one morph target); nothing in the data moves it, and no code for that was found in Vexx Decompiled.

Characters of a level whose animation a link changes get the expression of the new one. In the Hall of Heroes, Darby's
mouth and moustache were seen to move with this. None of it has its own test, or was compared with the running game.

## Not certain

- The jump is an animation of two pictures that repeats, so its event starts again 30 times a second, and "attack" becomes stronger
  than the 0.4 of one event. This follows from the code that was read, but was not compared with the running game.

## Missing

- Events that a level starts, as in `sumo_midboss` and `endgamefinal`, were not checked.
- The films do not play yet. Until then, `--model NAME --animation NAME --expression NAME` shows their faces.

## Checks

`vexxed-files ... check` plays every animation with expressions: 5 models, 204 animations, 19 486 pictures. All vertices exist,
and none moves more than 20% of the size of its model.

A frame of Vexx's vertices takes 3.3 microseconds, with and without the face (Apple M6). In the benchmark of `ac1`, the part
"Animation" is 0.02 ms before and after. Characters without expressions do no extra work.
