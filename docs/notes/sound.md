# Sound

How Vexxed plays the sounds of the game, and what is still open. File formats are described in `src/files/sound.hpp`.

## The parts

| Part | What it does |
|---|---|
| `src/audio/mixer.*` | Mixes up to 48 sounds, like the GameCube. Knows nothing about the sound card |
| `src/audio/sound_player.*` | Plays by number: chooses from the game's lists, with random volume and pitch |
| `src/audio/sound_output.*` | Gives the mix to the sound card, through SDL |
| `src/files/level_music.*` | Finds the music of a level |
| `src/player/vexx_sounds.*` | Decides which sounds Vexx makes |

## The sounds of Vexx

- **Animations:** `jinx.atr` links sounds to moments of an animation (`link_lists`), such as the steps. Vexxed reads these.
- **Actions:** the same file links others to a change of his mode, such as landing. These are written in `vexx_sounds.cpp`,
  because their conditions need more of the game than there is yet.
- **Ground:** the material of a triangle (`*Types`), or else the object (`a_mt`), says what it is made of. One bit is one kind:
  2 dirt, 3 grass, 4 metal, 5 sand, 6 snow, 7 soft, 8 squish, 9 stone, 10 water, 11 wood, 12 ice. Ground without a kind makes
  no sound, because the lists have no entry for it. Mostly unused and test levels have much of it.
- **Languages:** what is said is a list with the same words in five languages, and the condition 2 chooses one: 1 English, 3 French, 4 German, 6 Spanish, 7 Italian.
  Without a number all of them speak at once; the port did that until 2026-12-26. It begins with English, and takes over what the menus choose. Nobody speaks British (2) or Japanese (5).
- **Slots:** a new sound ends the last one in its slot. His voice is slot 2.

## Where the port is louder or quieter than the original

- Too many loud sounds at once get quieter together. The GameCube cuts the peaks off.
- A sound with a random volume or pitch counts its own value twice. This looks like a mistake in the original, but is kept.

## Open

- The jump is an animation of two pictures that repeats. By the code that was read, its sounds would repeat, too. What prevents
  that in the original was not found; here they play once.
- While he hangs on a ledge, the sound of grabbing comes back each time the animation repeats, every 1.7 seconds. That is what
  the code says. It was not compared with the running game.
- How level links tell day from night was read from the files, not from the code. Vexxed plays the night music of a level
  from 20:30 to 3:30, if it has any: the links for the music say 0.854167 and 0.145833 of a day.
- The levels of the Xbox version start and stop their music with the events `PlayMusic` and `StopMusic` for an object with the name
  `admin`. That is `AutoSpawnAdministrator`, which the original adds to each level. `LinkedLevel::AddDarbysMessages` adds these links, too.
  Without them, Timberdale is silent after the first scene (sound 1859, 13 seconds).
- When the search for a level's music finds an introduction and a track that repeats, the port plays the second after the
  first (four small games). Where it finds only an introduction (`monestary`, `down_the_drain`, `training_level`,
  `w4_minigame_tosshard`), a link of the level has to start what follows, as `monestary` seems to do with sound 6785. None
  of this was listened to in the running game.
- One sound of the type 135 (pieces that follow each other) cannot be played: 6779, `W04_PianoSegments`. No level and no code asks for it.
- Enemies make their sounds through links. No call that plays a sound was found in the original's creature code.

## Sounds of objects

`src/audio/level_sounds.hpp` plays them when a link says so. The rules were read in `link_events_front.cpp`, `sounds_tail.cpp` and
`audio_platform.cpp`.

- `DV` is the greatest distance at which a sound starts: below 0 any, 0 stands for 20 meters, and 30 if it is missing. Farther away it waits.
  With `F` 8 it also stops there, and starts again when the listener comes back.
- Sounds with the flag 32 in their description get quieter: volume = 1 / (1 + rolloff / nearest * (distance - nearest)), from `nearest` to
  `farthest`. Half of the direction to the side is added to the balance.
- The listener is where Vexx is, with the directions of the camera; without him, it is the camera.
- All of them are read when the level is loaded: about 0.2 seconds and up to 80 megabytes more in the largest levels.
