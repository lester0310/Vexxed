# Menus, and saved games

How Vexxed shows the menus of the game, and how it saves. Without options, the port starts like the original: with the legal screen, the
title and the main menu. `--menu NAME` opens another menu, and `--menu -` none.

## A menu is a level

The menus are levels in `data\levels\frontend`. Their objects are widgets: a place, a picture, a text, a color. What happens when a
button is pressed is said by the same [links](links.md) as in the other levels, so the port needs almost no code for a single menu.

| Part | What it does |
|---|---|
| `src/menu/widgets.*` | Reads the widgets of a menu and finds their places on the screen (`CWidget::FinalizeX` and `FinalizeY`) |
| `src/menu/menu_screen.*` | Draws them with their pictures, texts and effects (`CWidget::Render`) |
| `src/menu/menus.*` | Which menu is open, on its own or over a level, and what it asks of the program |
| `src/menu/saved_games.*` | Saves and loads |
| `src/game/level_links/level_menus.*` | The causes and events that only menus use: focus, buttons, parts of a level |

- A picture has its own size, scaled. But a widget with the number of a text, even one that does not exist, stretches it to its place.
- All pictures are drawn first, from the back to the front, and then all texts (`CFont::PrintString` only collects them).
- `Group.` shows and hides a part of a menu. A group whose number is in `a_gn` of an object is there from the start.
- `jscase` 10 hides and 11 shows all objects with a depth from `a` to `b`: the pages of the pause menu and the inventory.
- What a menu asks for after it has closed still happens. The pause menu opens the inventory that way.

## Buttons

| | Keyboard | Controller |
|---|---|---|
| Choose | Arrow keys or `W` `A` `S` `D` | Left stick or the cross |
| Accept | `Enter` or `Space` | `A` |
| Back | `Esc` or `Backspace` | `B` |
| Start | `Enter` | `Start` |
| Open the pause menu in a level | `Esc` or `Enter` | `Start` |

## Saved games

The original writes to the memory card the values marked `(save)` in the lists `data\history\*.hst`. Vexxed saves the same ones, as text:
each line is a file, the number of the value, and the value. There are four games, `game0.txt` to `game3.txt`, and `options.txt`.

They are in the folder that the system gives programs for their data, in `saves`; `--saves FOLDER` chooses another. With `--screenshot`,
`--record`, `--input` or `--frames`, nothing is written unless `--saves` is there, so a test never changes the player's games.

A link asks with the event `MemU.`, and the answer comes as the cause `MemU`: `C` is the bit of what was asked, and `S` the bit 2 + the number
of the error in `GC_MemoryCard.cpp`: 4 it worked, 0x40000 there is no file, 0x2000000 the file is damaged, 0x4000 it cannot be written.

The options hold the volumes from 0 to 2600: item 7 effects, 8 music, 11 speech. They work at once in the menus and in the level.

## Languages, and the page "Graphics"

The GameCube tells the original its language, so its menus never ask. But the disc has a menu with five flags, which nothing opens. The port shows it at the first
start, with the language of the computer chosen, and from the entry "Language" in the options.

"Graphics" in the options, or X in the pause menu, opens the port's own page, see [graphics-settings.md](graphics-settings.md). The choices are in `settings.txt`, next to the folder `saves`.

The menus are pictures of words. The disc has the English ones with 256 x 64 pixels, but most of the others only with 128 x 32, which looked blurry. The port enlarges them when a menu
opens (`src/menu/sharp_words.cpp`): it learns from the English pictures, and their halves, how each small spot of a letter looks when it is large. "Rumble", "Mono" and "Surround" are on the
disc in both sizes, so this could be measured: the error is 3 to 7 of 255, instead of 16 to 22. It takes about 40 ms for the first word and 6 to 10 ms for each other one. Very small letters, as in
"Guardar opciones", stay a little uneven.

"Extras" is left out. It holds nothing but the advertisement for another game, whose film (`LOW_2.wmv`) is not on the European disc, and the menu of the original cannot reach it either.

## Not certain, or missing

- Nothing here was compared with the running original yet. It follows the code of Vexx Decompiled and the files of the game.
- It was tried with files of input (`--input`). Nobody has pressed the keys or a controller in the menus yet.
- The inventory shows the hearts of each world ([hub.md](hub.md)). Its diary of Reia was not looked at.
- The first level begins with 9 seconds of black, and then a scene. See [scenes.md](scenes.md).
- The options menu sends the value divided by 2600, and the port takes it as it is, so 1300 is half. How loud that is in the original was not
  checked.
- The played time is not saved. Saving from inside a level (`ingamesave`) works after a wraith heart.
- "Surround" sounds like stereo.
