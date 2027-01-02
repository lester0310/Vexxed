# From heart to heart

How Vexx gets from a wraith heart to the hub, how the player chooses the next heart, and how he goes through the rifts. The rules come from the
source of [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled) and from the links in the game's own files. The port could not be
compared with the running original.

## 1. The way

1. Vexx takes a heart. The game is saved with its own menu (`ingamesave`).
2. He is in the hub, the Hall of Heroes (`data\levels\world4\gate_beta\gate_beta.atr`). A short scene shows the heart going into the ring in the
   middle. If the heart opens a new door, the camera shows it. After the very first heart, a scene of 53 seconds plays instead.
3. A door opens when he has enough hearts: door 1 always, then 2, 5, 11, 18, 26, 34, 42 and 50. The thing in the middle needs 60.
4. He stands on the plate in front of an open door. The menu `HUB_HeartSelect` opens. It shows the name of the world, its 8 to 10 hearts (black
   ones are missing), and a riddle about the chosen heart. The letters of the riddle turn from Astaran ones into ours.
5. After the choice, the rift behind the door opens. He sees the other world in it, and walks through.
6. The rift in the world leads back to the hub. The rift there is still open.

Other ways to the hub: "Quit Dream" in the pause menu, and a heart that he already has. It is only faintly there, but still leads him back.

| | Keyboard | Controller |
|---|---|---|
| Choose a heart | `Left`, `Right` | Stick, D-pad |
| Take it, or cancel | `Enter`, `Esc` | `A`, `B` |

**The inventory** (pause menu) uses the same code. It shows the hearts of the worlds he has seen, and with `E` (`R` on the controller) all hearts of all worlds.

**When no lives are left**, Vexx stays where he is, "Game over" appears, and after 10 seconds the game begins again with the legal text. The
links of `jinx.atr` and `gameover.atr` do that.

## 2. The saved values

The levels talk to each other through `game.hst`:

| Item | Meaning |
|---|---|
| 9 | Number of hearts |
| 52 | The world he is in; 10 is the hub |
| 56 | He carries a new heart |
| 57 | The door whose plate he stands on |
| 76 | The door whose rift is open |
| 85 | He must go to the hub: 1 with a new heart, 2 without |
| 100 | The chosen heart, counted from 1 through its world |
| 103, 104, 106 | A heart was selected; the menu was cancelled; there is a chosen heart |

`hearts.hst` 1 to 81 are the hearts. `inventory.hst` 1 to 9 are the worlds he has seen.

**A level hears all saved values when it begins**, after `Setup` (`CLevel::TriggerAllHistoryEvents`). The cause `History` with `IoS` 1 ignores
that. `IoS` does not mean "only new values", as we first thought. The marks in the inventory and "cancel" in the menu for the hearts need this.

**Which world he is in** (item 52, 1 to 9) comes from the file name of the level of that world, when it begins: `ac1`, `dragonsreach`, `ac3`,
`castle_interior`, `lower_island`, `daggercrag`, `world3_ext`, `world6`, `level3`. The page of Reia's diary in a world can only be taken with its
number there, and writes down that number.

## 3. The special cases

The event `jscase`, in `src/game/heart_choice.cpp`:

| `sc` | What it does |
|---|---|
| 0 | Writes the name of the world and the riddle, and puts its hearts in a row |
| 3, 4 | The next or the previous world he has seen |
| 7, 8 | The next or the previous heart |
| 9 | The first heart that is missing |

The event `Finger` lets an object point at another one. The light flies to the heart it points at.

## 4. The rifts

- A rift is an object with the code `Portal`. `PO_L` is the level behind it, `PO_N` the object there, `PO_T` how near he must be.
- Its front is its local +z. He is through when his middle passes the surface from the front.
- What goes in at the front comes out at the front: target · half a turn · inverse of the source.

The surface of a rift has a model of its own, a piece of rock, but the original never draws it: `CPortal::Update` ends with `SetRendered(0)`. What
closes a rift in the hub is the stone gate with the number of the door, 0.7 m behind the surface. It belongs to the level and is always solid. When
the rift is open, he is in the other level before he comes to the gate. In the port, the rock hid the gates at first, and Vexx seemed to walk into it.

The original keeps both levels in memory. The port loads the other one in the background as soon as the rift opens. That level stands still until he
is there. The original does the same: `SetUpdated(0)` when the rift opens, and `SetUpdated(1)` when he is through. For the picture, the port draws the other level first, but only where the opening is on the screen. Then it writes the depth of the opening,
so that the level around it is drawn as usual.

When he goes through, the camera is still 4 metres behind him. Until it is through as well, walls do not stop it, and the picture is still one of
the level he has left, with the new one in the rift (`DrawLeft`). That level stays in memory for this time and stands still. If the other level is not ready in time, he goes there as through a door, with a short dark moment.

**The doors of the first level** can only be looked into (`po_f` 1). Behind them is a level with nothing but a green whirl. The opening has the outline
of its model, which the original draws only into the depth of the picture. The third door lies flat, and one looks down or up through it.

**The paintings in the Hall of Heroes** are portals too, with `snapshot`: the original draws another place of the same level into their texture, as seen
from the object to which they point (`Finger`), `xfov` and `yfov` degrees wide. The port does the same in `src/video/live_picture.cpp`, only up to
60 m away from the camera. The table with the maze in `pyramid_below` is such a picture too, with the settings in its type. Its brightness was not
compared with the original. Cameras look along their own -z, and Vexx along +z.

After he has gone through, the camera needs 0.9 s to come to a place 0.8 m in front of the rift and 0.7 m beside its middle, and then follows him as usual.

A rift can only be looked through from its front. Where Vexx begins in front of one, the camera has no room but behind its surface, and sees him through it.

## 5. Where it is

| Port | Original |
|---|---|
| `src/game/hub.cpp` | (it keeps the hub in memory) |
| `src/game/heart_choice.cpp` | `CSpecialCaseLinkEvent` in `GameEvents.cpp`, `JinxedGame.cpp` |
| `src/game/portals.cpp` | `Portal.cpp` |
| `src/video/rift.cpp`, `src/files/model_cut.cpp` | the splitting planes of `Portal.cpp` |
| `OpenRift` and `GoThroughRift` in `src/app/level_change.cpp`, `DrawBehind` and `DrawLeft` in `src/scene/draw_scene.cpp` | `Portal.cpp`, `PlayerObject.cpp` |
| `FollowCamera::GoThrough` | (its camera follows by itself) |

All of it is tested in `tests/hub_test.cpp` and `tests/pickups_test.cpp`, except the drawing.

To try it: `vexxed --menu none --level 'data\levels\world4\gate_beta\gate_beta.atr' --play --value game,9,3 --value game,85,2 --from 0,2,8,180`.
`--value NAME,ITEM,VALUE` sets a saved value at the start.

## 6. How it was tested

With files of input and pictures: a new heart with saving, the scene in the hub, a new door; the scene after the first heart; choosing, moving to
the next heart and cancelling at door 1; through the rift into the first world and back; "Quit Dream"; a heart that he already has; the inventory
with two worlds; the last life. The background loading was tried three times in the running game, always without the dark moment.

Vexx also went once through the rift of each other door, 2 to 9, with a picture before and after. The way back was only tried in the first world.

The 60-heart rift in the center was tested separately on disc. It leads to the Shadow Realm (`endgamefinal.atr`). A full run through the ending is still open.

The menus have a copy of the saved values. A new level must fill it again (`enter` in `src/app/program.cpp`), because the menu that saves the game is still open in
its first frame. Without this, a new heart that was taken while a rift was open brought the old values back: the rift stayed closed, item 103 stayed 1, and
the next chosen heart opened nothing and held Vexx for ever. Tried in one run: the medal of the air suit in Dragonsreach, saving, a heart, saving, the hub, and
another heart at door 1.

## 7. Not certain, or missing

- Nothing was compared with the running original. The size and speed of everything come from the code and the files.
- **Certain:** the numbers of hearts, the tables of the riddles, the order of the saved values, when a rift is crossed.
- **Inferred:** where he comes out of a rift if he goes through as through a door (1.2 metres in front of it).
- `po_f` 1: he can look into the rift while it is on, but not go through (`CPortal::IsAutomatic`). The seven in the first level are like that. Without this rule Vexx left the level
  through its big door.
- A heart opens the menu that saves the game 5.5 s after he takes it, and that leads to the hub. The last heart of the first level is removed
  after 4.4 s, so its own links go on there: to the Hall of Heroes. The port asks for the hub only if the heart has asked for the menu.
- The other level has no particles or shadows as long as he only looks into it. That nothing moves there is right.
- The level he has left has no sky while the camera is still in it. In the two rifts that were tried, the frame of the door filled the picture.
- In the last 0.4 m before the camera is through, only the new level is drawn.
- For a rift without `PO_L`, the port looks for a named exit in the same level. If it finds one, it moves Vexx there (`src/scene/vexx_part.cpp`).
- After a new heart, Vexx throws its power into the ring (`gate_blast_start`). The links of that animation make the light on his claws and the beam.
- He has no movements of his own for the modes `idle` and `lose_powerup` of the scenes. He just stands there.
- The display with the health stays visible under the menu for the hearts.
- The first picture with two levels prepares the materials of both. With all 2000 objects of the world behind door 7, that was more than Aurora can
  hold, and the port stopped. Now two objects for each model are enough.
- When he takes a heart, he turns towards it, but the camera of this scene only follows the heart. If he touches the heart from the other side, the
  heart hides him.
- Once, one of six programs that were started at the same moment waited for ever for a material (in Aurora, `find_pipeline_impl`). It did not happen
  again.

## The cubes below the pyramid

In `pyramid_below` the ball above the floor has six rifts, one to each room of the cube (`escher_1` to `escher_6`), and a button that turns it to the next. The original
keeps this hall loaded while Vexx is in a room, so the ball stays as it was. The port does the same: `Hub::IsCubeRoom`, and `GoBack` in `src/app/level_change.cpp`. The
saved values are given to the hall when he comes back, and its own links then put him beside the ball. After a death it is loaded anew, as in the original.
