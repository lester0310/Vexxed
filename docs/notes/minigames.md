# The small games

Four levels in `data\\levels\\multiplayer` are small games against shadows of Vexx. He comes to them from the big worlds, and each has a heart.
A fifth one, `w6_minigame_fighthar`, is only a leftover: see below.

| Level | Game | In the port |
|---|---|---|
| `w2_minigame_tdropeas`, `w5_minigame_tdrophar` | tiles that fall when somebody leaves them | works: `src/game/tile_game.hpp` |
| `w1_minigame_tosseasy`, `w4_minigame_tosshard` | rings to collect in an arena | works: `src/game/ring_game.hpp` |
| `w6_minigame_fighthar` | a fight | nothing to do |

**The fight was never finished.** Its referee has the class `MiniGame: RumbleReferee`, which the original program does not know, and no other level leads there. The files only
have numbers for it (wind, and how far blows throw). So there are no rules to follow, and the port leaves it as it is.

What they share (rounds, points, coming back after a fall) is in `src/game/mini_game.hpp`.

The rules are in `Referee.cpp` (for all), `FallAwayGameReferee.cpp` and `FallAwayGameAI.cpp` (tiles), and `RingsGameReferee.cpp` and `RingsGameAI.cpp` (rings) of Vexx
Decompiled.

## Falling tiles

- 8 x 8 tiles, each 2 long. When a player leaves one, he gets a point. The links of the tile do the rest: it hides for 4 seconds, and a rotten one
  (`game2_fallingplatforms.atr`) takes its place. That one crunches after 0.2 seconds, falls with half the gravity after 0.3, and is gone after 3. Players can stand on it without a
  point, until somebody touches its side: then all go through it (`CTriggeredPlatform`). Until 2027-01-01 the port left it out, and the tiles only vanished.
- Three shadows play in the first round, two in the second, one in the third. The number of rounds is the saved value 21 of `Multiplayer.hst`.
- The links of the level count down and say `RoundStart` to the referee, and `nextround` 4 seconds after the end. A round takes 30 seconds.
- Whoever falls comes back after 3 seconds, above the first tile that is free.
- At the end: the value 29 shows "Round Over", 28 "Vexx Wins!" (only in the last round). With fewer points than every shadow, Vexx has to leave (`PlayerLost`), and the rounds
  begin again. With the most points in the third round, the heart appears. If he is neither the best nor the last, the round counts all the same; in the third round it is
  then played again.
- The loser dies: when the round is over, the player with the fewest points (the first such shadow, or Vexx if he has fewer than every shadow) falls dead as soon as he stands on the ground (`CStateHold::Update` of `CWaitForRespawnAI`, `MiniGame::HoldPlayers` here). Nothing protects him from it. The point where a losing shadow began ends with it. In these levels a death costs no life and loads nothing; when it is Vexx, the links of the referee send him out.
- After a round everybody is held (`CWaitForRespawnAI`): no speed sideways, and who is in the air only falls. Who is below the arena at that moment comes back at once.
  Who falls later stays below, except after the last round: then he comes back after 1 second, so that Vexx can reach the heart.
- A shadow goes to the neighbor for which it turns least, waits 0.2 seconds before a sharp turn, and jumps over gaps. It moves with the same code as Vexx (class `Vexx`), with
  a stick that the rules push.

## Rings

The rounds, points and texts are those of the falling tiles. The numbers below are in `ringsreferee.atr`.

- When fewer than 5 rings are left, 20 new ones fall from the referee's place high above the arena, 1 to 7 from its middle. In the level with an `ArenaHole` (`tosshard`) it is 6 to 7, and
  a ring that comes into that part, or leaves the `ArenaRegion`, is lost. Rings hardly bounce (elasticity 0.2). They have no model: the effect of their type shows them.
- Whoever touches a ring has it. Its own links make the sound, one for Vexx and another for a shadow, and the sparks.
- **Blows cost rings, never health.** The third slash, the uppercut and the kick shake out 20 %, the ground blast 50 %, but at least one. They fly out of the player, and nobody can take them
  before they have touched the ground. The first two slashes only let him flinch; the third one, the uppercut and the kick throw him up into the air. An uppercut beats a slash,
  and two equal slashes at almost the same time throw both. Shadows do nothing to each other.
- A shadow runs to the nearest ring that no other shadow wants, along the way points of the level. With Vexx right beside it, it strikes (three slashes, or a jump and a kick), but
  only one shadow at a time. Past the hole it sometimes makes a long jump. Without a ring it goes to one of the six `VexxPoint`.
- Who falls comes back after 3 seconds: Vexx above his start, a shadow above its point.

## Also from this work

- **Texts of a level on the screen**: widgets of a level in which Vexx plays are drawn now (`MenuScreen::ForLevel`), such as "Round One", or the map of the
  sunken `ruins` with its soul jars and air bubbles. Only menus showed them before.
- **The stick follows the camera that is shown.** While a level had its own camera, the stick went by the hidden one behind Vexx. The original takes the camera that is shown
  (`GetBlendedCamera` in `PlayerObject.cpp`).
- Channels of Vexx can move other objects: the disc below him.

## Decisions, and what is not there

- In the original the third round without a win is not clear from the code: the value 21 would become 3 and then 4. Here at most three rounds count.
- The original has a camera for small games that keeps all players in view (`MiniGameCameraBehavior.cpp`). Nobody ever sees it: the cameras of these four levels are
  always on, and win over it. So the port does not have it.
- After the last round Vexx can move again as soon as he stands on the ground, as in the original (`IsFinished`).
- Shadows and Vexx push each other apart (`MiniGame::SeparatePlayers`); nobody collides with a dead player. Vexx can throw a shadow off the tiles with his claws, but with the tiles the shadows never strike. A tile that somebody touches only from the side does not fall because of a shadow.
- **What is seen and heard of the shadows** comes from their own file, `minigameshadowvexx.atr`: the light behind their claws, dust, steps, jumps (`ShadowEffects` in
  `src/scene/shadow_effects.cpp`). Their sounds are quieter the farther they are from Vexx. A shadow that loses lies dead for 3 seconds, then it explodes and vanishes.
  Not used are links for what shadows never do here: powers, swimming, faces.
- The shadows throw no shadow on the ground. In the original only the first player does (`ShadowManager.cpp`).
- Rings: in the original, a shadow looks at itself by mistake when it asks whether another one wants a ring, and the third slash throws along x only. Here both do what was meant.
- Rings: `KnockupStrong` is 40, but Vexx can move no faster than 30 (`fMaxSpeed`), so a throw is cut to 30. That is *inferred*. Who is struck flies about 16 high, and often off the arena.
- Rings: the blow of a shadow is one ball in front of it, not one at each claw, and has no sparks. The original has none either: the links for a blow ask for a creature or a wall, and a player is neither (`CPlayerAttack::ApplyPlayerAttack`). A shadow that lies on the ground does not get up early by striking, as it can in the original.
- Rings: more than 64 at once are not possible; then the oldest one disappears.
- Rings: a script lost `tosshard` in the first round (16 points), and won `tosseasy` (22, 34 and 57 points; the first two rounds were only not lost).
- On 2027-01-01 a first round of all four was played with a script that only walks: countdown, points, tiles, rings and "Round Over" work, and the loser goes back to the right world.
- Nothing was compared with the running original. A script has won the game with tiles (points 61, 60 and 95), so how hard it is for a person is not known.
