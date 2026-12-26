# Dragonsreach

The first level of the second world (`data\levels\world2\final\dragonsreach\dragonsreach.atr`), played in the port with a script
that moves the controller. This note says which hearts can be taken, what they need, and what was repaired for that. Numbers with
`#` are ids of objects in `dragonsreach.ati`. Nothing here was compared with the running original.

## 1. The hearts

| Heart | Item of `hearts.hst` | Where | What it needs |
|---|---|---|---|
| #132 | 16 | In a cage of crystals | The stone: value 69 of `game.hst`. The power itself lies in another level (`fheroes`) |
| #513 | 15 | On the balloon, (-24, 57, 46) | The wings: value 71. The power (#118) lies in this level |
| #506 | 18 | Above the spinning platform #527 | Six soul jars, #543 to #548 |
| #19 | 11 | Above the claw #640, (-64, 112, -40) | A walk along the bone of the arm |

There are also 111 shards, so the heart for 100 shards can be won here. This was not tried in this level.

## 2. What was played

- **#132, the whole way on foot.** From the start to the stone platform at (-114, -207), then as a stone to the cage at (-97, -89). The
  30 seconds are enough, but only four were left. The game began with `--value game,69,1`.
- **#513, in parts.** The warp pad #122 at (-122, 84, -128) carries Vexx to the high rock with the power. With the power he goes to the platform
  with the wings at (-97, 81, -72), and glides through the rings to the balloon in 13 of the 20 seconds. The pad, the power and the glide
  each work. The ways on foot between them were only computed (from the floors of the level), not walked to the end.
- **#506, in parts.** All six jars can be taken, and then a scene shows the heart. It hangs 2.4 m above the platform, so he must
  jump for it from there. The way from jar to jar was not walked in one go: Vexx was put near the jars.
- **#19, from the last signpost.** The bone of the arm (#644) is the way. It begins at the signposts #369 and #371 at (-127, 77, -79) and rises without a gap to the claw at
  (-79, 101, -44). Four jumps are needed: over the knob at (-113, 84, -51), on to the claw, on to its finger, and from there to the heart. A script did it in 17 seconds.
- **The way to that signpost is only computed.** The planks #510, #509 and #512 lead *down* to it from the high rock with the power, and the warp pad #122 leads to that rock. From below
  it cannot be reached: the bouncer #531 to #534 at (-122, 60, -87) throws him to the plateau at height 69, and the bone is 8 higher. **Open:** the way up to the pad. It
  probably goes over the bone of the leg, from (-79, 64, -142) to (-105, 74, -149), where there are shards.

After a death the level begins again. The jars stay taken, and the scene shows the heart again. **Inferred:** so does the original.

## 3. What was repaired

- **The crystals did not break.** They ask for value 49 of `game.hst`, "he is made of stone now". The links of Vexx's own type set it, and the
  level did not hear them. See [powers.md](powers.md).
- **The warp pad swallowed him.** It hides Vexx, makes `warpfireball.atr`, and sends that along the path `WarpPlayer3`. At the end of the path
  the ball fetches him and shows him again. Objects that events make wait in the level from the start, and this one was missing
  from that list (`CountSpares`), so he stayed hidden for ever. At least seven other levels use the same ball.
- **He could walk while he was hidden.** An object that is hidden (`Hide`) is not moved; now the player does not move Vexx either.
- **A power led to the hub.** The menu that saves the game opens after a heart and after a new power. Only a heart ends the level.

## 4. Not tried

The entrances to `ruins` (three pools) and `RibCity`, the ball that leads to a small game, the moving platforms #528 and #529, the
rift for day and night (#389), and the hearts at night.
