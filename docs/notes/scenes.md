# Scenes in the levels

26 December 2026. Read from the code of Vexx Decompiled (`CameraBehavior.cpp`, `CameraPointAttractBehavior.cpp`,
`BlendedCamera.cpp`, `VexxTextMessage.cpp`, `HUD.cpp`) and from the files on the disc (GJXP51). Not compared with the running
original.

A scene is nothing but links: an object, usually a "dummyactor", sends a list of delayed events. The first level begins with
one of about 90 seconds. Then the lessons follow, each with a short scene of its own.

## 1. The camera

- Objects of the kind `CameraAttractor` pull the camera to themselves, or the point where it looks (`affectstarget`). They wait
  until `Turn on`, and `Turn off` ends it.
- `timetoreachmaxstrength` is the time until it is there; 0 is a cut. `timetoturnoff` is the same for the end; below 0 is a cut.
- `cinematicpriority` makes the others weaker, including the camera behind Vexx.
- Several points share the camera: it is in their middle, and each one moves it to itself by its strength.
- The camera follows its place like a weight on a spring (20, damped by 1.1 times the root of 20). The point where it looks
  follows the mean of its last three steps. Walls do not stop it.
- The event `Camera` with `do` 16 changes the angle from left to right to `tfv` degrees in `fvct` seconds (-1: the usual one).
  128 leans by `rdt` degrees in `rtm` seconds, 256 stands upright again. The other bits are not done.

Code: `src/game/camera_shots.*`, test `camera_shots`.

## 2. The texts

- The event `jmsg` names a text of a file (`w_tmf`, `w_tmn`) or contains it (`vm_t`). The texts wait for each other.
- Each letter first comes in the old writing (`astaran24font`) for 0.2 seconds, becomes small, and grows again as a letter that
  can be read. There is one every 0.05 seconds, or four times as many with `fast`.
- `dctl`: Vexx stands still until the player presses A. Holding A makes the letters 20 times as fast. Without `dctl`, a text stays
  for `t` seconds after its last letter, or 3 if there is none.
- Three lines fit. More move up, or with `autp` wait for A.
- `<1>` to `<11>` in a text are pictures of buttons, `<pause>` waits for A, and `<respond ...>` for one of the buttons Y, X, A, B.
- When a text is over, its target gets the cause `Vmsg`. The first level uses this to go on.
- `t` below 0 ends all texts, without `Vmsg`.

Code: `src/menu/messages.*` (without graphics, test `messages`) and `src/menu/stage.*` (drawing).

## 3. Bars, and who has the controller

- `jhud` with `a` 1 moves dark bars into the picture in 1.1 seconds, and 2 takes them out.
- `Controller` takes the controller away from Vexx, or gives it to another object. That one then listens to buttons: Start skips the
  scene. Vexx does not move, the camera cannot be turned, and the pause menu does not open meanwhile.
- `Set` with bit 64 hides Vexx, because an actor (`Cinema_Vexx`) plays him.
- **An object that removes itself still does what is due in the same frame.** The first level needs this: Start removes the object
  after 0.002 seconds, and it starts the first lesson after 0.001, but stands later in the list.

## 4. In a wide window

The box of the texts has no left end, because a 4:3 screen does not show it. The port continues it with a mirrored part.
The bars cover the whole width.

## Not certain, or missing

- Nothing was compared with the running original: not the times, not the places, not which way the camera leans.
- **Inferred:** after a text with `dctl`, Vexx always gets the controller back. The code of the original seems to do so only if he had it before,
  but then nothing would give it to him in the first level. One object takes it away again half a second after such a text,
  which only makes sense if he had got it.
- **Inferred:** that a removed object finishes its frame. In the original it seems only to be marked.
- The other bits of `Camera` are not done: other distances, another target, weights.
- `jfeat` (what Vexx does while he waits) and `jhud` 4 (the counters leave for a moment) do nothing yet. While there are bars, the [display](hud.md) is hidden.
- Only the first level was looked at. Its scene, skipping it, and the first two lessons work.
