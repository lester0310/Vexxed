# Which discs work

Vexxed detects GameCube, PlayStation 2 and Xbox disc images. The table lists the releases tested so far. Choose it on the first run, which [copies the files that the port reads](game-folder.md), or give its path on the command line.

| Disc | Works | Tested with |
|---|---|---|
| GameCube, Europe (`GJXP51`) | everything that is ported | the game itself. All other notes are about it |
| GameCube, other regions (any `GJX...`) | should work: the same files are looked for | **not tested**, no such disc was at hand |
| PlayStation 2 | levels, characters, menus, sounds, movies (see below) | the final European disc and the demo of December 2002. The November 2002 prototype is experimental (see below) |
| Xbox | levels, characters, menus, sounds, movies (see below) | the prototype of 15 January 2003. A final disc was **not tested** |

The game plays by the rules of the European GameCube version with every disc, because only that code is known. Levels, objects and texts
are those of the disc.

To check that every level still loads on each disc, without a window:

```bash
python3 tools/check_levels.py orig/rom.rvz
```

Pass additional supported images after the RVZ to check them in the same run.

## November 2002 PlayStation 2 prototype

Only `XXXX_123.45` uses the early boot menu's response for missing options, the default third slash timing (0.9 seconds)
and the earlier `put_heart_in_gate` animation. The health meter can load without the air bubble and power fill pictures.
Its menus number their objects in another way, their entries name the next one, and the languages cannot be chosen. So
`port_entries.cpp` finds the entries by their pictures, joins the new ones to the others, and lets the languages take the focus.
There is no German, and in the other languages some words of the menus stay English.
Setup keeps the disc ID in `SYSTEM.CNF`, so the same fixes apply after installation.

## What is different

- **Movies:** those of the PlayStation 2 (`.PSS`) and Xbox (`.xmv`) are played only by a build that has [our own FFmpeg](ffmpeg.md). Without it, the game
  goes on without them.
- **Android:** the movies of the PlayStation 2 and Xbox are always left out, see [android.md](android.md).
- **PlayStation 2:** plainer light. Its levels have no light in textures, and its pictures have fewer colours.
- **Xbox:** a little darker (about a tenth), because the detail textures are not weighed as there.
- **Xbox:** hot air does not bend the picture, see [particles.md](particles.md).
- A few textures are missing on the discs themselves, such as some of `maproom`. What uses them is white.

## How it works

1. **The disc** (`src/files/game_disc.*`): GameCube images through Aurora; `disc_folders.*` reads the folders of the other two.
2. **The archive** (`tree_archive.*`): little-endian on the others. The Xbox has three archives, which are joined, and files beside them.
3. **The files** (`other_consoles*.cpp`, `other_sounds.cpp`): each is brought into the form of the GameCube when it is read, so nothing
   else in Vexxed has to know about consoles. Links that are only for some consoles are marked as those of the GameCube when they are for
   the console of the disc. The one exception is `saved_games.cpp`: the menus of the Xbox know only one number for all errors. The formats are described in `src/files/other_consoles.hpp` and
   [ps2-discs.md](ps2-discs.md).

Aurora has only a certain amount of memory for the vertices of one frame, and the program ends when that is full. So the pieces of
models are cut by where they are, as on the GameCube, and what the camera cannot see is not sent.
