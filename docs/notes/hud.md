# The display while Vexx plays, and what he collects

26 December 2026. Read from the code of Vexx Decompiled and from the files on the disc (GJXP51). Not compared with the
running original.

## 1. The display

| Where | What | Value |
|---|---|---|
| At the top | Wraith hearts, soul jars, shards | `game.hst` 9, 8, 7 |
| At the top right | The power of his claws: a bar for each 100 points, the first one at the right | `game.hst` 96; 97 is the most, 300 in a new game |
| Over the power, when a level begins | The name of the world | `game.hst` 52 |
| At the bottom left | A ring with a piece for each of his 6 points of health, from red to yellow | |
| In the ring | Lives | `game.hst` 1 |
| Around the ring, only under water | A bubble that goes round once while his air lasts, and leaves small ones behind | |

- A number that grows flies to its place in 0.4 s. A new number of lives comes from the middle of the picture.
- The last piece of health flashes. With 2 s of air left, the ring shakes.
- **The power.** Each blow that hurts a creature gives 3 points: 2 from the light `Power.atr`, which the links of Vexx make, and 1 that flies to the
  bars as a number (`game.hst` 115). A number below the bars adds these up and disappears after 3 s. When all bars are full, they flash.
- **Combos.** While a creature cannot move because of his blows, more blows add (blows on this creature)² × (creatures that cannot move) points
  to `game.hst` 115, and each light is worth as much as the sum. The number goes back to 0 when all of them can move again. With 2000 points an
  extra life jumps out of the creature.
- **The name** appears in the letters of the Astarans, which grow to their height in 0.5 s. After 2 s the usual letters take their place, and after 5 s
  they go too. On the GameCube this happens only when a level begins, not when the number changes. The name covers part of the bars, because
  both have nearly the same height in the files and in the code. *Not certain* that it looks like this in the original.
- While a scene shows its bars ([scenes](scenes.md)), everything moves out of the picture.
- The positions are parts of the screen of the original. In a wide window they keep their size and stand at the left or right edge.
- The original brightens the finished picture with the display on it, so the port does too (see [lights](lights.md)).

## 2. What Vexx can take

A **pickup** is an object of the kind 512 (`TYPE` of its `.atr`) with a ball around it (`COLS`; its size is the diameter). If one
of the three balls of Vexx's body touches it, its links get the cause `Taken`. They do the rest: count, sound, light, and disappear.

| Object | What happens |
|---|---|
| `shards` | Shards + 1. A ball of light flies to his hand. With 100 shards a wraith heart appears |
| `souljarblue` | Soul jars + 1 and a yellow flash. The jar spins for 2.5 s |
| `freeman` | Lives + 1 |
| `health` | Health + 1. Creatures leave it when they die, but bosses do not. It jumps around for 10 s |
| `wraithheart` | Hearts + 1, all health, and its own saved value. He hangs in the air for 5.5 s and becomes light |

**What stays taken:**

- A heart has a value of its own in `hearts.hst` (`A_HIF` the file, `A_HII` the number; the event `Hist` without a file means this
  one). It is saved. A heart that he has is only faintly there (opacity 0.3).
- Shards, jars and lives have an "instance value" (`InstV.`, `lc_iv`), by level and `Id`. It stays when he dies or leaves the level, but is
  not saved. The event `Hist` with `fnc` 14 forgets all of them, for example "Quit dream" in the pause menu.

**After a heart** the game is saved with its own menu (`ingamesave`), and Vexx goes to the hub, where the next heart is chosen. See
[hub.md](hub.md).

**When he dies**, he loses a life, and the level begins again with a health of 6. After the last life, the game is over. At the start of his death
his links hear `Died`. They take his power (`lose_powerup`), and `Hist` with `Fnc` 14 sets all values back that are marked neither `(save)` nor
`(persistent)` in the lists. So **the shards and soul jars are 0 again, and all of them are back in the level**. If he had 100 shards and had not taken
the heart yet, it is gone, but he can collect the shards for it again.

## 3. Objects that appear

The event `SpawnActor` makes a new object: the light that flies to his hand, the heart for 100 shards, the health of a creature. The port loads
some of each kind together with the level, 12 lights, 6 of health, 8 of power and 1 of the others. They wait until one is needed. If all are there, the
one that came first begins again.

## 4. Where it is

| Port | Original |
|---|---|
| `src/menu/hud_items.cpp`, with `tests/hud_items_test.cpp` | `GameHUD.cpp`, `InventoryCounters.cpp`, `HealthMeter.cpp` |
| `src/menu/hud.cpp` draws it | the same, and `PowerBar.cpp` |
| `src/menu/level_name.cpp`, with `tests/level_name_test.cpp`; `src/menu/stage.cpp` draws it | `autospawnadministrator.atr`, `AstaranLevelName.atr`, `LevelNames.atr` |
| `src/game/pickups.cpp`, with `tests/pickups_test.cpp` | `HandleCollisionFromActor` in `actor_collision_response.cpp`, `CLinkEventToSpawnActor`, `ActorInstanceValues.cpp` |
| `AddSpares` in `src/game/level_effects.cpp` | (it loads them when they are needed) |
| `UpdateLife` and `KeepHeart` in `src/main.cpp` | `JinxedGame.cpp`, `wraithheart.atr` |

## 5. How it was tested

With files of input and pictures: shards, a jar, a heart with saving, the same heart after a death, the health of a puggle, the air under water, and
a fall that costs a life, also with 100 shards and 3 jars (both are 0 afterwards). The name of the hub and of Timberdale, on the way through the
rift. The bars with 150 and 300 points, and what a blow on a puggle adds. **Not seen:** an extra life, and how the heart for 100 shards appears.

## 6. Not certain, or missing

- Nothing was compared with the running original. How large and bright the display is, and how long everything takes, comes from the code.
- `Fnc` 14 with the name of a file sets back only this file. The original always takes all of them, but it tells the hub about the chosen heart before
  that, and the port only afterwards.
- **The last life**: see "Things that hurt Vexx" in [links](links.md).
- **The full power** lets him light his claws, see [attacks](attacks.md). Combos fill it faster.
- While he takes a heart: the lightning on his hands, the light of his glove, and moving up and down by 0.2 m.
- Objects with the setting `A_ALP` below 1 are now drawn translucent, also those that have nothing to do with this. That should be right, but only
  a few were looked at.
- If more than 12 lights fly at once, the first ones end early.

## Countdowns

`countdowns.cpp` has the rules of `CCountdownDisplay`: a picture slides in from the right in 0.9 seconds, the digits appear in 0.3 seconds, and then the time runs, in
real seconds. Each new number is a little larger for 0.1 seconds, and ticks with the sound 5703. When the time is over, the object that started the clock
hears the cause `Jcntdwn`. 16 levels have one: slides, buttons that open something for a short time, small games, and the places where Vexx gets a power.

Seen in the port: the ice slide (45 seconds). That the time runs out was only tested in `countdowns_test.cpp`. Pictures and sounds other than the usual ones
are not read; no level has others. Not compared with the running original.

**Where a model is drawn.** An actor file can raise or lower its model (`grnd_y`, `CActor::RenderMatrix`). Besides the characters, only the page
of Reia's diary does so visibly: it hangs 0.68 m above its position, around which the game's rays start. Where Vexx takes it does not move.

