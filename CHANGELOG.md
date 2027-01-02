# Changelog

## Not released yet

- The main menu tells when there is a new version, and `Y` opens the download page. Nothing is downloaded by itself, and it can be turned off
  ([more](docs/notes/updates.md))
- The settings have a page "Help", with the version and the logs: save them as one file, or share them on Android, for a bug report
- Block Puzzle: half of each block that Vexx breaks stays in the wall, and a jump on the button brings the blocks back
- The setting "Lava glow" is now called "Glowing lights": burning claws, fireballs, lanterns, candles, fires, lamps and the blue signs of the
  hub shine on Vexx and his enemies too, and fireballs, their explosions and the claws also light the ground and the walls
- Small games against the shadows: when a round is over, the player with the fewest points falls dead, nobody runs or slides on, and who has fallen off comes back at once, as in the original; the death costs Vexx no life
- The settings have a page for the keyboard and mouse, and instead of it one for the controller while one is connected. Each has its own camera
  speed and directions, and "Defaults" resets only the page shown. Settings from before stay as they were
- The texts of the settings name only the device in use: the keys, or the buttons while a controller is connected
- The button layout "GameCube" is now called "Consoles", because discs of three consoles work
- The Cheats page says with every cheat that cheats are not part of the original game and can cause bugs
- Android: the status bar does not stay on the screen any more after a swipe in a menu or a message
- While the Sumo of Timberdale pulls Vexx, and after a tackle, the stick still moves him, as in the original; only the buttons do nothing then
- The points of blows and combos are shown with touch buttons too, beside the health meter
- Logs, and a report after a crash, in the folder `logs` beside the saved games ([more](docs/notes/logs.md))
- The port is compared with the original game in a test level of its own, with its objects and enemies ([more](docs/notes/compare.md))
- Vexx falls on at once when he runs over an edge; he stopped in the air for a moment
- Health and other pickups are taken at the distance of the original, and a health that stands in a level hops as it should
- A blow that pushes an enemy away lifts a low enemy less, as in the original
- Fixed a crash in levels that show a lesson, such as the training level
- Enemies know again when Vexx falls, sneaks, swims or hangs at a ledge: these were mixed up, so a falling Vexx counted as swimming
- Enemies as in the original: a Moddax bites where it looked, a BlastBug is stunned by a blow on its shell, a Goo Beast comes again
  after a touch, a Boulder Dasher gets up after its time however often it is pounded, and nobody gives up a chase by the clock
- No head bounce on Shadow Wraiths, Shadow Creeps, Floppers and TikToks
- Bosses as in the original: the Monster Yabu breathes fire at once when Vexx hangs at a ledge, and walks around him for 2.5 seconds
  in all; the last Yabu throws the next ball at once, and a ball hit the wrong way flies on past Vexx; Rex can only be stunned by
  who falls into his room
- After a death, things that Vexx made and left in a level (such as the heart for 100 shards) do not lie there any more
- Platforms that go or stop when boarded turn on and off, and their links hear of it
- Harmful and bouncing things follow their own settings, not whether they are turned on
- The sun and the moon begin where the level says (an angle in degrees)
- Levels can make Vexx larger, smaller or lean, switch his gravity off and stop his head from following things
- Creatures that a level makes harmless do not hurt Vexx
- A level's clock that is set by a switch passes each minute on its way, so what happens at a time of day is not skipped
- A platform that waits for Vexx waits again after it was put back
- A dead Vexx is not taken by a rift; after a small game he drops in without control, as in the original
- A Puggle goes on with its attack after it has touched Vexx, and a BlastBug comes again at once
- A heavy door or other thing that turns takes Vexx along its turn, as in the original. So the known trick of the original works: a
  high jump in the doorway of the Summit of the Sages, and the doors push him out of the level
- Cameras of levels: two at once mix as in the original, a circling camera of a scene follows without delay, and the view finds
  Vexx faster for a moment after he left the picture

## 0.1.0-beta

The first public version, for Windows, Linux, macOS and Android.

- The whole game as a native program: levels, enemies, bosses, small games, powers, menus, movies, music, and speech in five languages
- Setup from your own GameCube, PlayStation 2 or Xbox disc image ([which discs work](docs/notes/discs.md))
- Wide screens up to 32:9, up to 4K, and 30 to 240 frames per second or no limit
- Keys that can be changed, two layouts for controllers, vibration, and touch controls on Android
- Mods with new models, textures, levels and worlds, imported in the menu ([more](docs/notes/mods.md))
- Vexxed Level Editor, to change levels and make new worlds ([guide](docs/notes/editor.md))
- Cheats and level select

Known limits are in the [README](README.md#help).
