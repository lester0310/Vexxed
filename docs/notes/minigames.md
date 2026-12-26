# The small games

Five levels in `data\\levels\\multiplayer` are small games against shadows of Vexx. He comes to them from the big worlds, and each has a heart.

| Level | Game | In the port |
|---|---|---|
| `w2_minigame_tdropeas`, `w5_minigame_tdrophar` | tiles that fall when somebody leaves them | works: `src/game/tile_game.hpp` |
| `w1_minigame_tosseasy`, `w4_minigame_tosshard` | rings to collect in an arena | only the level and its clock |
| `w6_minigame_fighthar` | a fight | only the level and its clock |

The rules are in `Referee.cpp` (for all), `FallAwayGameReferee.cpp` and `FallAwayGameAI.cpp` (tiles), and `RingsGameReferee.cpp` and `RingsGameAI.cpp` (rings) of Vexx
Decompiled.

## Falling tiles

- 8 x 8 tiles, each 2 long. When a player leaves one, he gets a point. The links of the tile do the rest: it hides for 4 seconds, and a copy of it falls.
- Three shadows play in the first round, two in the second, one in the third. The number of rounds is the saved value 21 of `Multiplayer.hst`.
- The links of the level count down and say `RoundStart` to the referee, and `nextround` 4 seconds after the end. A round takes 30 seconds.
- Whoever falls comes back after 3 seconds, above the first tile that is free.
- At the end: the value 29 shows "Round Over", 28 "Vexx Wins!" (only in the last round). With fewer points than every shadow, Vexx has to leave (`PlayerLost`), and the rounds
  begin again. With the most points in the third round, the heart appears. If he is neither the best nor the last, the round counts all the same; in the third round it is
  then played again.
- A shadow goes to the neighbor for which it turns least, waits 0.2 seconds before a sharp turn, and jumps over gaps. It moves with the same code as Vexx (class `Vexx`), with
  a stick that the rules push.

## Also from this work

- **Texts of a level on the screen**: widgets of a level in which Vexx plays are drawn now (`MenuScreen::ForLevel`), such as "Round One", or the map of the
  sunken `ruins` with its soul jars and air bubbles. Only menus showed them before.
- **The stick follows the camera that is shown.** While a level had its own camera, the stick went by the hidden one behind Vexx. The original takes the camera that is shown
  (`GetBlendedCamera` in `PlayerObject.cpp`).
- Channels of Vexx can move other objects: the disc below him.

## Decisions, and what is not there

- In the original the third round without a win is not clear from the code: the value 21 would become 3 and then 4. Here at most three rounds count.
- After the last round Vexx can move again when the heart appears.
- Shadows and Vexx go through each other, and blows between them do nothing. A tile that somebody touches only from the side does not fall because of a shadow.
- The shadows throw no shadow, and make no sound.
- Nothing was compared with the running original. A script has won the game (points 61, 60 and 95), so how hard it is for a person is not known.
