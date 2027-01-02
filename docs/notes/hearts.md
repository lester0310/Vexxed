# The 81 hearts

Can every heart be reached in the port? The numbers and names are those of the game's own files; the levels are those with the heart in them.
The initial review on 2026-12-26 used code and level links. The notes below distinguish full routes, partial runs and scripted checks.
This page checks the result. What is built next comes from [the plan](next-steps.md).

| Mark | Meaning | Hearts |
|---|---|---:|
| ✅ | Taken in the port, from its start to its end | 1 |
| ⛔ | Cannot be reached: something that it needs is missing | 0 |
| 🔶 | Very likely cannot be reached: the way needs something that is missing, but nobody looked for a way around it | 0 |
| ❓ | Must be tried: something on the way is missing, and there may be another way | 2 |
| ⬜ | Nothing known is missing, but nobody has taken it in the port yet, or it was not written down | the others |

The hub doors open at 1, 2, 5, 11, 18, 26, 34, 42 and 50 hearts. The [60-heart rift](hub.md) was tested separately. A full run to the credits is still open.

## World 1

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 1 | On top of the Tree | `ac1` | ⬜ |  |
| 2 | Encounter with a Sumo | `ac1` | ⬜ | The maintainer won all three rounds without assistance. The heart comes down to 4.3 above the ring, as the level says, and a crouch jump takes it (seen with a test program that won the fight). |
| 3 | Whirling Rocks | `ac1` | ⬜ |  |
| 4 | Into the Minaret | `minaret` | ⬜ |  |
| 5 | Three Towers | `ac2_exterior_dry` | ⬜ | All three towers open now. The way inside was not tried. Once all three are done, the heart appears (links played without the game, 2027-01-01) |
| 6 | Mysterious Soccerball | `ac1` | ⬜ | The ball can be kicked, and a goal shows the heart. The way from its place to the net was not tried |
| 7 | Sundial World 1 | `sundial1` | ⬜ |  |
| 8 | Lava Suit Run Timberdale | `ac1` | ⬜ |  |
| 9 | Timberdale Souljars | `ac1` | ⬜ |  |
| 10 | 100 shards |  | ⬜ |  |

## World 2

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 11 | Tip of the Claw | `dragonsreach` | ⬜ | Taken by a script from the last signpost on |
| 12 | Hop and Drop 1 | `w2_minigame_tdropeas` | ⬜ | A script won the game |
| 13 | 3 wells into the ruins | `ruins` | ⬜ | The six red soul jars bring the heart, from each of the three wells (links played without the game) |
| 14 | Rib City | `ribcity` | ⬜ |  |
| 15 | Flight to the island | `dragonsreach` | ⬜ | Taken in parts |
| 16 | Lava Suit Run Dragonreach | `dragonsreach` | ✅ | A script walked the whole way, see [Dragonsreach](dragonsreach.md) |
| 17 | Sandcastle Minaret | `sand_minaret` | ⬜ |  |
| 18 | Dragonreach Souljars | `dragonsreach` | ⬜ | Taken in parts |
| 19 | 100 shards |  | ⬜ |  |

## World 3

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 20 | 3 Stone Heads | `ac3` | ⬜ | He can lift, carry and throw the heads now |
| 21 | Electric Fish | `fish_pond` | ⬜ | The fish chase Vexx, and each one that swims through the ring lifts the platform (seen on 2026-12-27). The button on it brings the heart (links played without the game) |
| 22 | Lower Temple | `hiddencity` | ⬜ |  |
| 23 | Upper Temple | `hiddencity` | ⬜ |  |
| 24 | Inner Demon | `w4_minigame_tosshard` | ⬜ | Hard game, not won yet |
| 25 | Flight Across the Neverglades | `ac3` | ⬜ |  |
| 26 | Relight the Statues Eyes | `ac3` | ⬜ |  |
| 27 | temple Souljars | `temple` | ⬜ |  |
| 28 | 100 shards |  | ⬜ |  |

## World 4

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 29 | Breakout | `castle_interior` | ⬜ | Both consoles on, then the stick: the 12 blocks were cleared in a test, and the heart came out |
| 30 | Piano | `piano_interior` | ⬜ | Played on 2026-12-26: there is a clear way up to it without the updraft. The updraft works, but it throws him away and is not the way |
| 31 | Clock Tower | `castle_interior` | ⬜ |  |
| 32 | Down The Drain | `world3_ext` | ⬜ |  |
| 33 | Inside the Box | `castle_interior` | ⬜ |  |
| 34 | Aquarium Tower minigame | `w1_minigame_tosseasy` | ⬜ | A script won the game |
| 35 | Sundial World 3 | `sundialworld` | ❓ | Its poles move, and now he moves with them. The way was not tried yet |
| 36 | Souljars Chandelier | `castle_interior` | ⬜ | The jars hang high. The updrafts work now; the way was not tried |
| 37 | 100 shards |  | ⬜ |  |

## World 5

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 38 | Panic Room |  | ⬜ |  |
| 39 | Podling Garden | `podling_garden` | ⬜ | Crates, keystone, flower and the twelve buttons work, and the heart appears (links played without the game, 2027-01-01). Nobody has pushed the crates all the way by hand yet |
| 40 | H2O Sculpture |  | ⬜ |  |
| 41 | Return of the Sumo | `sumo_midboss` | ⬜ |  |
| 42 | High inside Volcano | `inside_volcano` | ⬜ |  |
| 43 | Chess | `inside_ghost_ship` | ⬜ |  |
| 44 | Sundial World 4 | `w4_sundial` | ⬜ |  |
| 45 | Leviathan | `inside_leviathan` | ⬜ | The chest opens with one of its 64 codes only, and the heart appears (links played without the game) |
| 46 | The Below Souljars | `lower_island` | ⬜ |  |
| 47 | 100 shards |  | ⬜ |  |

## World 6

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 48 | Rumble in the Monastery | `monestary` | ⬜ |  |
| 49 | Rising Arena | `risingarena` | ⬜ |  |
| 50 | Block Puzzle | `block_puzzle` | ⬜ |  |
| 51 | Mummy Boss | `mummyarena` | ⬜ | The fight is there, and the heart comes after it. To try: win it |
| 52 | Extending the Lighthouse | `daggercrag` | ❓ | The plates that turn Vexx over leave him hanging |
| 53 | Sundial World 2 | `sundial2` | ⬜ |  |
| 54 | Smash the Monastery Roof | `daggercrag` | ⬜ |  |
| 55 | Daggercrag Souljars | `daggercrag` | ⬜ |  |
| 56 | 100 shards |  | ⬜ |  |

## World 7

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 57 | Mech Head | `world3_ext` | ⬜ |  |
| 58 | Water Head | `waterhead_interior` | ⬜ | The water rises when he steps on the button of the nose. The other two buttons were not tried |
| 59 | Rings into the Lantern | `shaft` | ⬜ |  |
| 60 | Black and White statues | `pyramid_below` | ⬜ |  |
| 61 | Sundial World 5 | the sundial of world 5 | ⬜ |  |
| 62 | Pumphouse minigame | `w5_minigame_tdrophar` | ⬜ | Hard game, not won yet |
| 63 | Souljars in the Escher Cube | `pyramid_below` | ⬜ | The first cube was finished, from its crystal to the way back; with six jars the heart appears. The ways through the cubes were not tried |
| 64 | 100 shards |  | ⬜ |  |

## World 8

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 65 | Windmill | `world6` | ⬜ |  |
| 66 | Ice Slide | `world6` | ⬜ |  |
| 67 | Igloo | `igloo_inside` | ⬜ | He can lift and throw things now; not tried with the snowballs |
| 68 | Catacombs |  | ⬜ |  |
| 69 | Floating Platforms | `world6` | ⬜ |  |
| 70 | Labyrinth | `labyrinth_maze` | ⬜ |  |
| 71 | Flight Under the Island | `world6` | ⬜ | The upward winds work. The flight was not tried |
| 72 | Ship Cannons and Souljars | `world6` | ⬜ | Vexx sits at the cannon and fires, and the balls hit the ice walls |
| 73 | 100 shards |  | ⬜ |  |

## World 9

| Heart | Name in the files | Level | | What is missing, or known |
|---:|---|---|---|---|
| 74 | Generator Rings | `level3` | ⬜ |  |
| 75 | Left Path | `level3` | ⬜ |  |
| 76 | Right Path | `level3` | ⬜ |  |
| 77 | Heart of the Citadel | `theheart` | ⬜ |  |
| 78 | Compass |  | ⬜ |  |
| 79 | Sundial World 6 | `sundial6` | ⬜ |  |
| 80 | Citadel Souljars | `level3` | ⬜ |  |
| 81 | 100 shards |  | ⬜ |  |

## How to keep this up to date

1. When somebody has taken a heart in the port, from entering the level to the hub, change its mark to ✅.
2. When a missing part is written, change ⛔, 🔶 or ❓ to ⬜, and then try the heart.

See also [what is ported](../PORTING-PROGRESS.md) and [from heart to heart](hub.md).
