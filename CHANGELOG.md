# Changelog

## Not released yet

- Vexxplorer and the Level Editor write logs too, with a report after a crash. They are in the folder `logs` of the game, and "Save logs" takes them
  along ([more](docs/notes/logs.md))

## 0.1.1-beta

New:

- The main menu tells when there is a new version, and `Y` opens the download page. Nothing is downloaded by itself, and it can be turned off
  ([more](docs/notes/updates.md))
- The settings have a page "Help" with the version and the logs. Save the logs as one file, or share them on Android, and attach them to a bug report
- "Glowing lights", called "Lava glow" before: burning claws, fireballs, lanterns, candles, fires, lamps and the blue signs of the hub now shine on
  Vexx and his enemies too. Fireballs, their explosions and the claws also light the ground and the walls
- The keyboard with the mouse and the controller have a page each in the settings, with their own camera speed and directions. The page of the
  controller is there while one is connected. Your settings stay as they were

Fixed and changed:

- Block Puzzle: half of each block that Vexx breaks stays in the wall, and a jump on the button brings the blocks back
- Podling Garden: the crates stop where they belong, and the keystone falls onto them and not through the ground
- Small games against the shadows end as in the original: the player with the fewest points falls dead, and nobody moves on after the round. It
  costs Vexx no life
- The texts of the settings name only the keys, or only the buttons while a controller is connected
- The button layout "GameCube" is now called "Consoles", because discs of three consoles work
- The Cheats page says that cheats are not part of the original game and can cause bugs

## 0.1.0-beta

The first public version, for Windows, Linux, macOS and Android.

- The whole game as a native program: levels, enemies, bosses, small games, powers, menus, movies, music, and speech in five languages
- Setup from your own GameCube, PlayStation 2 or Xbox disc image ([which discs work](docs/notes/discs.md))
- Wide screens up to 32:9, up to 4K, and 30 to 240 frames per second or no limit
- Keys that can be changed, two layouts for controllers, vibration, and touch controls on Android
- Mods with new models, textures, levels and worlds, imported in the menu ([more](docs/notes/mods.md))
- Vexxed Level Editor, to change levels and make new worlds ([guide](docs/notes/editor.md))
- Cheats and level select
- Logs, and a report after a crash, in the folder `logs` beside the saved games ([more](docs/notes/logs.md))

Known limits are in the [README](README.md#help).
