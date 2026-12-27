# What Vexx's body does on top of his animations

The animations know nothing about the ground or about what is near him. The original changes some of his bones after each animation. The port does the same in
`src/player/vexx_posture.cpp`; the rules are in `PlayerObject.cpp` and `InterestManager.cpp` of Vexx Decompiled.

| Bones | What | When |
|---|---|---|
| 0, hips | His legs stand at a right angle to the ground | On the ground |
| 1, back | Turns back by the same angle, so that he stays upright. Leans into curves, up to 20 degrees | Always, but not while he slides |
| 0, hips | Leans to where the player steers, up to 35 degrees | While he slides |
| 47 and 51, feet | Lie flat on the ground, which is felt below each foot | While he slides |
| 45 and 49, legs | Bend up to 70 degrees, so that they do not go into the wall: a ball of 0.2 goes from 0.7 behind him to his middle, 0.3 lower | While he holds on to something |
| 3 and 4, neck and head | Turn to something interesting | In the animations whose setting `mf` contains 8 |
| 9 and 10, eyes | Look straight ahead from the head | In the same animations |

## Numbers

- The ground: he follows it by 26% in each frame, on slides by 13%. The middle of this turn is 0.35 below his hips.
- Curves: half of the angle by which his way has changed in one frame, times his speed. He follows by 13%.
- Slides: two thirds of the angle to where the player steers, times the square of his speed divided by 100. He follows by 2%.
- Neck: up to 50 degrees up, 70 down and 30 to a side. Head: 30, 80 and 60. Both follow by 4%, and begin or end within about 0.2 seconds.

## What he looks at

The setting `inte` of an object, or of its type, says how near he must be. The best one has the smallest part of its own distance, lies within 100 degrees to each side, and nothing
solid may be in between. If something is, he looks at nothing, not at the second best.

Few things have it: the hearts and the climbing rocks of `ac1`, the statues with faces, the Shriekers and the statues of the Podlings in `podling_garden`, some invisible points, such as in
the Hall of Heroes and at the sundial of world 4, and of the creatures only the Sumo, Darby and Yabu as a monster. **So it is right that he does not look at usual enemies.**

The dog Rex uses the same list. For him, `castle_interior` has 16 invisible boxes that everyone notices from 1000 units away, so there Vexx looks at empty places too, also in the original.

Statues and Shriekers stand on things that belong to the level. From most places these are in the way, and then he does not look: seen in `podling_garden`.

He does not look while he begins to walk or run (for one second), nor in small movements while he stands.

## Decisions

- The original measures the ground as the mean of five frames. The port leaves this out, because he follows slowly anyway.
- His head goes to its direction in equal steps of time, also when there are more or fewer than 60 frames in a second.
- Shadows in the small games move like him, but look at nothing.
- The first-person view also turns his chest. The port has the view (`src/player/look_around.cpp`), but does not turn his chest there.
- Nothing was compared with the running original.
