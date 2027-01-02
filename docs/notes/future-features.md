# Possible features

Ideas for later, in the order in which they seem worth doing. Nothing here is promised. What the port already has is in the
[feature comparison](pc-port-features.md), and what a release still needs is in the [release checklist](next-steps.md).

Most of it comes from a comparison with other ports on 31 December 2026: Ship of Harkinian, 2 Ship 2 Harkinian, sm64coopdx, OpenGOAL, Starship,
SpaghettiKart, Ghostship, zelda3, DevilutionX, OpenMW, Perfect Dark, OpenLara and Render96ex.

**Size:** small, medium or large is a guess. When something is done, change its state here and add a line to the feature comparison.

## First: small, and useful for the beta

| # | Feature | Why | What is there already | Seen in | Size | State |
|---|---|---|---|---|---|---|
| 1 | Log file and crash report | Bug reports can say more than "it closed" | [Logs](logs.md) | Ship of Harkinian | Small | Done, not released |
| 1b | Notice of a new version | Players hear of new versions | [Updates](updates.md) | | Small | Done, not released |
| 2 | Change each button of a controller | There are only two layouts to choose from | The keys of the keyboard can be changed on the page "Keyboard" | zelda3 | Small | Open |
| 3 | Autosave | Progress is only saved in the menu after a heart | Saved games are written safely, into a new file first | Ship of Harkinian, zelda3 | Small | Open |
| 4 | Import saved games of the GameCube | Players can go on with their old game | `SavedGames::ImportOriginalSave` reads them and has a test, but nothing in the game calls it | | Small | Open |
| 5 | Weaker flashes | Safer and more comfortable for players who are sensitive to light | Screen shake can be lowered; all flashes go through `src/game/screen_flash` | zelda3, Starship, Ship of Harkinian | Small | Open |

## Next: medium

| # | Feature | Why | What is there already | Seen in | Size | State |
|---|---|---|---|---|---|---|
| 6 | Sounds and music in mods | They are the main thing that mods cannot replace | Custom worlds play their own `.wav` music | Ship of Harkinian, zelda3 | Medium | Open |
| 7 | Look around with the gyro | Finer than a stick | Aurora gives the sensors of the controller (`PADSetSensorEnabled`) | | Medium | Open |
| 8 | Record the input of the player | A bug or the route to a heart can be played again exactly | `--input` plays such files, but nothing writes them. The steps of time must be recorded too | zelda3 | Medium | Open |
| 9 | Load a changed mod at once | Makers of mods see their work without leaving the level | A change shows when the next level begins | sm64coopdx | Medium | Open |

## Later: large, for playing again

| # | Feature | Why | What is there already | Seen in | Size | State |
|---|---|---|---|---|---|---|
| 10 | Timer and splits for speedruns | A reason to play again, and a community | The saved games count the played time | Ship of Harkinian, OpenGOAL | Medium | Open |
| 10b | Achievements | Goals beside the hearts: bosses, small games, moves and hidden places | The saved games know the hearts and the played time, and the links of a level tell when something happens. Cheats and custom worlds must not count ([a first idea](#achievements)) | | Medium | Open |
| 11 | Randomizer for the hearts | 81 hearts and the doors that count them seem to fit well. It needs rules, so that each game can be finished | [The hearts](hearts.md), [the hub](hub.md) | Ship of Harkinian, Ghostship | Large | Open |
| 12 | Scripts in mods (Lua) | New behaviour without a new build | Mods change models, textures, levels and worlds | sm64coopdx, OpenMW | Large | Wait until makers of mods ask: what scripts use must then stay the same |

### Achievements

A first idea, nothing is decided:

- **On the computer only:** no account and no server. They are kept beside the saved games and count for all four slots.
- **What for:** all hearts of a world, all 81 hearts, each boss, a boss without being hurt, the small games, a long combo, 100 shards in a level,
  and finishing the game.
- **How they show:** a short message in the style of the game, which can be switched off, and a page with all of them in the menu.
- **Fair:** none while a cheat is on, or in a custom world.
- **First check** that each one can be reached: most [hearts](hearts.md) have no confirmed playthrough yet.

## Also possible

Seen elsewhere or noted earlier, without a place in the order.

| Feature | Note |
|---|---|
| Menus and texts read aloud | Ship of Harkinian does this for blind players |
| Snapshots: save and load at any moment | zelda3 and Ship of Harkinian have them. All of a running level would have to be saved |
| Compare more with the original | zelda3 can compare the memory in every frame. [Our traces](compare.md) cover short scenes |
| Tell the player about a new version | sm64coopdx also installs it. The program would have to ask a server, so it needs a setting |
| Shaders that players make | Ghostship has them. Needs support in Aurora |
| HDR output | [Blocked by Aurora](graphics-settings.md#4-not-certain-or-missing) |
| Surround sound | "Surround" in the options sounds like stereo. Starship has 5.1 |
| Version for iOS or for the browser | Ghostship has both |
| "Mature Effects" of the original | Cut content; the game has no switch for it |
| Bungie-head and Balloon-head | [Only their names are left](cheats-and-debug-modes.md) |

## Not for now

| Feature | Why not |
|---|---|
| Playing together online | The game is made around one player: camera, links, scenes and saved values |
| Ray tracing and ambient occlusion | They do not fit the way in which Aurora draws |
| Older consoles | Much work for few players |

## Small things left from the logs

- Tell the player at the next start that there is a report of a crash.
- Keep `vexxed.pdb` of each Windows package, so that its reports lead to a line of code.
- Print what an exception says on Windows too.
