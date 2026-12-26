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
- **Slots:** a new sound ends the last one in its slot. His voice is slot 2.

## Where the port is louder or quieter than the original

- Too many loud sounds at once get quieter together. The GameCube cuts the peaks off.
- A sound with a random volume or pitch counts its own value twice. This looks like a mistake in the original, but is kept.

## Open

- The jump is an animation of two pictures that repeats. By the code that was read, its sounds would repeat, too. What prevents
  that in the original was not found; here they play once.
- While he hangs on a ledge, the sound of grabbing comes back each time the animation repeats, every 1.7 seconds. That is what
  the code says. It was not compared with the running game.
- How level links tell day from night was read from the files, not from the code. Vexxed always plays the music of the day.
- An introduction is not followed by its music (`monestary`, `w4_minigame_tosshard`).
- One sound of an unknown type cannot be played: 6779, `W04_PianoSegments`.
- Distance and direction, sounds of objects and enemies, and the volumes of the options menu are missing.
