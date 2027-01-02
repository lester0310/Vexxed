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
- A `CameraVector` stays at the same side of Vexx, or of whom the camera follows: its z axis, with its length, is the way from him to the camera. Regions turn it on,
  so that corridors, gratings and ladders are seen from the best side. It goes through walls, except with `camcollisionwhileactive` (9 of 235).
  The port then stops it in front of the wall; the original lets it slide along the wall.
- **The player can turn some of these cameras away** (`preventusercameracontrol` 0: 139 of the vectors, 102 of the others). It lets go, and takes the camera again
  `turnbackoncountdown` seconds after he has stopped, or never with 0 and -1. The links can turn it off or on meanwhile.
- **When a camera of any kind lets go**, the usual one goes on from there (`ResetFollowCoordinates`), so nothing jumps and Vexx keeps his direction.
  Only `timetoturnoff` below 0 cuts back to where it was.
- A `CameraCircle` (44 objects) keeps the camera on a circle around itself, on Vexx's side (`CameraCircleBehavior.cpp`): `playerverticaldifference` above him, or as high as the
  object (`cameraylocked`), and at most `maxyawdifference` degrees beside him. With `additionalradius` the camera is that far behind him instead, and never nearer to the middle than
  `minimumradius`. The fights with Yabu need this: their cameras are tied to him, so he and Vexx are both in the picture. `playercamerahorzoffset` and `playercameravertoffset`
  are not for the circle, although its type sets them.
- **An object that pulls the point where the camera looks can pull the camera as well** (`SuggestedPosition` in `CameraBehavior.cpp`): with both `playercamerahorzoffset` and
  `playercameravertoffset` above 0 it goes so far behind Vexx, on the line from the object through him, and so far above that line. So the fight with the Sumo (8 and 4.5) is seen
  from close behind Vexx, with the Sumo in front of him. Walls stop it. About 20 objects in 11 levels set both or one of them; without it the camera stayed where it was, far away.
- A `CameraPath` is such an object that moves along its path, as far as a `LineMonitor` tells it: 0 is the start, 1 the end, and each part of the path counts by its length.
  So the camera goes beside Vexx through a corridor with pistons. With `preventusercameracontrol` 0 the player can still turn the camera. With `Behavior` 2 the object slides along its path by itself, and keeps 4 to 6 metres from Vexx: around the cage with a heart in `world3_ext` (in `castle_interior` it has no path, and stays).
- Several points share the camera: it is in their middle, and each one moves it to itself by its strength.
- The camera follows its place like a weight on a spring (40, damped by 8.94, as `CBlendedCamera::Setup` takes them from the settings of the game). The point where it looks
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
- With the buttons of the phone (`showsActions`), a text shows the picture of the move in place of the letter, the same as on the button to press.
  `menu/action_buttons` says which: mostly it follows from the button, and a table has the texts where it is another move, such as the high jump.
  Yes and No in a question can be tapped, and a tap beside them does nothing. With a controller the pictures of the disc come back.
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

## 5. The first level from start to end

All eight lessons were played with a private helper that steers Vexx, and then the exit: walking, jump, long jump, high jump, swimming,
climbing, the four attacks, 100 shards, six soul jars, the wraith heart, and the door to the Hall of Heroes. Lessons 1 to 5 were played in
one go; 6 and 7, and 8 with the exit, were each started directly with the name that the lesson before sends (`task_6a`, `task_8a`).
The lessons need these rules, which count for all levels:

- **An object with `TurnOn` 0 is off at the start** and waits for the event `Turn on`. In this level, 21 regions do.
- **An object that is fixed to Vexx** (`MachConn` with `es` 2 and `a` 4) gets the cause `ParentModeChange` when he does something new. In this
  way a lesson knows that he has jumped or struck.
- **Links may hide Vexx** (`Turn invisible`, `Turn visible`). The Hall of Heroes begins without him, because a double plays his part in the scene.
  In the last level the setting `HIDE` -1 of Vexx himself does this from the beginning.
- **A double jumps to another place within its animation.** Whether an animation moves the object or only its picture is up to `mf`, see [creatures](creatures.md).
- **Links may move Vexx:** `Move`, `Turn`, `Hold`, `Release` and `ChCh` of his place, his heading, his speed along his own axes, and his opacity.
  They take effect with the next frame (`LevelLinks::Output::VexxOrder`). Farther than 2, the camera begins anew behind him.
- **The mode `pulse_jump`** lets him jump high, through a door above him.
- **The camera enters and leaves regions too**, with the kind 0x1000 (`Camera.cpp`). Water waits for it: only then does the box go away that
  brings Vexx back when he falls, and he can dive.
- **As many spare objects as the level can make at once** are loaded: here 100 shards.

At a door Vexx takes a step back within his animation (`open_doors`, `cinema_crouch`). Their modes carry nothing along (`mf`), so the pose shows
that step; without it his claws were inside the door.

## Not certain, or missing

- Nothing was compared with the running original: not the times, not the places, not which way the camera leans.
- **Inferred:** after a text with `dctl`, Vexx always gets the controller back. The code of the original seems to do so only if he had it before,
  but then nothing would give it to him in the first level. One object takes it away again half a second after such a text,
  which only makes sense if he had got it.
- **Inferred:** that a removed object finishes its frame. In the original it seems only to be marked.
- **A camera that stands** (`Camera` with 16384) gives no place of its own, so one point alone has the camera at once, however slowly its strength grows.
  And a point to look at only wants a place behind Vexx (`PlayerCameraHorzOffset`) while the camera follows somebody. The maze in `pyramid_below`
  needs both: Vexx is 200 m away from the table that shows him. Compared with the running original: the camera is over the table 0.6 s after the button.
- `Camera` with 32 and 64: the camera follows the target, or stays where it looks (`Play::SetFocus`). 1024 and 2048: the stick moves Vexx as this
  target looks, or as usual. The paintings in the Hall of Heroes need all four: he walks in the painting while the camera stays in the hall.
- `Do` 0x1000 lets the scene listen where the target is, and 0x2000 where Vexx is again. 43 scenes do it: a door that opens far away is heard from near.
- Not done: more things to keep in view (1, 2), other distances (4, 8), 0x4000 and 0x8000, and a fixed direction (0x10000, 0x20000).
- In the first scene of the hall, `Set on=16384` holds the animation of `Cinema_Vexx` for 4.17 s. Without this he was too early, and sank into the slab.
- `jfeat` (what Vexx does while he waits) and `jhud` 4 (the counters leave for a moment) do nothing yet. While there are bars, the [display](hud.md) is hidden.
- Only the first level was looked at. It works from the opening scene to its exit, see section 5.
- The mode `fake_run`, with which a scene lets Vexx run into a door, is ignored: he slides or stands there. `vexx_idle`, `underwater_swim` too.
- When a scene lets Vexx disappear (`ChCh` of his opacity), he does so at once and does not fade.
- Under water, the picture does not move in waves (`PostWW`).
