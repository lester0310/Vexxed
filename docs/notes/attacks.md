# Attacks and Vexx's own effects

How the original attacks work, and how the port has them. File names are those of Vexx Decompiled, `src/game`. Numbers
in brackets are the modes of the original.

## 1. What the button does

`AttemptToHandleActionButtonPress` (`player_claw_slash.cpp`). A press that comes too early waits up to 0.3 s.

| He is | Then | Port |
|---|---|---|
| standing or moving | slash (57) | `Slash1` |
| in the first slash, after 0.18 s | second slash (58) | `Slash2` |
| in the second slash, after 0.26 s | third slash (59); after 0.45 s he charges a smash (212) | `Slash3`, `Charge` |
| in the third slash, after 0.9 s | first slash again | `Slash1` |
| in a smash (60), after 0.32 s | launch (62) | `Launch` |
| in a strong smash (213), after 0.32 s | uppercut (61) | `Uppercut` |
| crouching | uppercut (61) | `Uppercut` |
| in the air | kick upwards (91), once in each jump | `FlareKick` |
| falling for 2 s or more | dive (92), then stuck in the ground (115) | `Dive`, `DiveLand` |

**Charging:** if the button stays down until the animation 212 ends, he holds the smash (214). Released before 1 s it is
the normal one (60), later the strong one (213). After 1.5 s it starts by itself.

**Crouch in the air** is the ground blast (56), if nothing solid is within 0.4 below his feet. Within 0.1 s after a jump it
is the high or far jump instead. **Jump** ends an uppercut that has become slow, or a dive (98).

These times and speeds come from `jinx.atr`; `VexxSettings` reads them.

## 2. How he moves

- **Slashes** turn him at once towards the stick, by at most 90 degrees. The animation carries him forward: the port reads
  this way from the animation and moves him with it, so that walls still stop him.
- **Uppercut:** the animation carries him up as well, about 3.75.
- **Kick:** 18 up, three times the gravity on the way up, no speed to the side at first.
- **Ground blast:** he stops in the air for 0.33 s and sinks a little. At 0.533 s he shoots down, and this pushes him up with a speed of 8; only
  then he falls. The push is not in the code but in `jinx.atr`: a link of the animation sets the channel 20, his speed upwards (`ReadRecoil`).
  **Missing:** the camera looks 1.5 lower meanwhile, and its picture gets wider.

## 3. His effects

`jinx.atr` has a list of links for each animation (`link_lists`), which start effects at certain moments, and links that
wait for a change of the mode, such as the light around his hands in a double jump. `LinkRunner` runs both. The effects
sit at hot points, such as his hands and feet, and move with his bones. `ModeName` gives the names of the modes.

A blow shows two things that belong together: the curved blade of the glove (`sword_glove.par`, a gray model at the hot points
`glove_left` and `glove_right`, for 0.8 seconds), and a weak trail between the claws and the palm (`punch_01`, `swipe_2_l` and others),
of which each part is gone after 0.075 seconds. The blade must stay on the glove, although its particle does not follow a parent.

The jumps are a pose of only two pictures that repeats. Their effects start once, when the pose begins. **Open:** whether
the original does exactly the same.

## The stabs (Fury, 220-223)

- They begin when the button is pressed again within 0.18 s of the first slash, and that slash has hurt a creature that is still alive, nearer than
  1.75 and less than 75 degrees to the side. The left and the right hand take turns. Each stab lasts 0.11 s and 0.06 s more.
- They go on as long as the button is pressed at least every 0.2 s, but for 12 stabs at most. Then comes the last one, which strikes like a third slash.
- The creature (mode 11, `StunnedByFury`) is held 0.8 in front of him, and 0.35 (`cfapyo`) below his middle. Only it is struck. Even without health it
  dies only after the last stab, once it has landed.
- He can jump out of them, or kick up with the crouch button.

**Slashes aim.** After each attack he remembers the nearest stunned creature within 5 and 60 degrees (`fMaxTargetRadius`, `fRange`). If the next slash comes within
1.5 s, it turns him to it and not to the stick.

A creature that was just hurt loses no more health for some time (`hstime`), but blows still push and stun it.

## 4. What is missing

- **Hits.** The animations also say when and where an attack hurts (`jatd`). Four kinds of enemies are hit by it, see [creatures](creatures.md). Things cannot be broken yet.
  Shaking of the picture and of the controller is missing too.
- The attacks of his suits.
- **The dash uppercut** (191), an uppercut while running. The code reads three numbers for its speed. No file of the game
  has them, and no code that sets them was found. The port does the normal uppercut instead.
- None of this was compared with the running original game yet.
