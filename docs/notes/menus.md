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

A world from a mod has one more game, `worlds/NAME.txt`, see [mods](mods.md#custom-worlds). While Vexx is in it, no link can reach the four games.

A link asks with the event `MemU.`, and the answer comes as the cause `MemU`: `C` is the bit of what was asked, and `S` the bit 2 + the number
of the error in `GC_MemoryCard.cpp`: 4 it worked, 0x40000 there is no file, 0x2000000 the file is damaged, 0x4000 it cannot be written.

The options hold the volumes from 0 to 2600: item 7 effects, 8 music, 11 speech. They work at once in the menus and in the level.

## Fingers

The menus can be tapped: `src/menu/menu_taps.*` for those of the disc, and `page_taps.*` for the pages with the settings. See [android.md](android.md#what-is-different).

Enter and a tap press A and Start at once, as some screens only know Start. In the pause menu, Start goes on with the game, so "Quit" closed the menu again.
`WithoutNeedlessStart` leaves only A where the entry with the focus feels it.

## Languages and settings

The GameCube tells the original its language, so its menus never ask. But the disc has a menu with five flags, which nothing opens. The port shows it at the first
start, with the language of the computer chosen, and from the entry "Language" in the options.

Choose **Settings** in Options or in the pause menu. The tabs cover [graphics](graphics-settings.md), the keyboard or the controller, cheats and [mods](mods.md). The choices are in `settings.txt`, next to the folder `saves`.

Only one of the pages for the keyboard (with the mouse) and the controller is there: that of the controller while one is connected. Both are `ControlsPage`, with another
list of rows (`ControlsKind`). When a controller comes or goes while the settings are open, the page becomes the other one at once, with its first row chosen (`ControlsPage::Show`);
a key that it waited for is given up, and no setting changes. "Defaults" resets only the rows that are shown. "Touch buttons" is on both, if there is a touchscreen. Android has one page, "Controls", whose rows for the camera change the stick, the finger and a mouse at once.
The texts of these pages name only the device in use (`NamesKeys`): the keys without a controller, such as the one chosen for flying, and else its buttons. The pictures of
the buttons at the bottom are still those of the disc.
In `settings.txt`, `camera-sensitivity`, `invert-camera-x` and `invert-camera-y` are for the stick and the finger, and `mouse-sensitivity`, `invert-mouse-x` and `invert-mouse-y`
for the mouse. A file from before the mouse had its own values gives it those of the stick.

The menus are pictures of words. The disc has the English ones with 256 x 64 pixels, but most of the others only with 128 x 32. Both look blurry on a large screen. The port draws them anew
when a menu opens (`src/menu/sharp_words.cpp`), with 1024 x 256 pixels, and smaller copies for smaller screens:
1. The small ones are enlarged twice. It learns from the English pictures, and their halves, how each small spot of a letter looks when it is large. "Rumble", "Mono" and "Surround" are on the disc
   in both sizes, so this could be measured: the error is 3 to 7 of 255, instead of 16 to 22.
2. The black letters are separated from the glow behind them. The letters are enlarged four times with sharp edges, and the glow stays soft. In a light picture, the white letters are the black ones of
   the dark picture, moved by two pixels up and to the left, so both come from the same shape.

A few words have letters that are too small on the disc for this: "Guardar Opciones", "Borrar Archivo", "Supprimer Fichier" and "Optionen Speichern". They are set
from single letters of the larger pictures, and so are the words that are wrong on the disc (see below), and "Graphics" and "Mods", which the original does not have (`made_words.cpp`).
The gray words, such as "Empty", have a darker glow than the blue ones, so `FindLetters` measures them against a curve of their own.

The first step takes about 0.1 to 0.2 seconds for the first menu in Spanish, French, German and Italian. So its results are kept in the folder `words`, next to `saves`, with 64 KB for most words. A
damaged file, or one of another disc, is made again, and the folder may be deleted at any time. The second step takes 1 to 2 ms for each word, and is done at each start. The letters of the fonts, for the hints, the dialogues and the numbers in the
game, are enlarged in the same way, in 4 ms.

"Extras" is left out, and "Mods" is in its place, see [mods.md](mods.md). "Extras" holds nothing but the advertisement for another game, whose film (`LOW_2.wmv`) is not on the European disc, and the menu of the original cannot reach it either.

## Corrected translations

The Spanish, French, German and Italian texts of the discs have many mistakes. The best known is "Giro al Eje" (a spin to the axle) for "Warp to Hub". The port corrects them while it reads them
(`src/files/text_corrections.cpp`, with one table for each language in `src/files/corrections_*.cpp`). The files of the game stay as they are, and the English texts, too.
- A row names a text, the wrong words and the right ones. Every disc has its own wording, so where the wrong words are missing, or a mod has other ones, nothing changes.
- Besides typing mistakes, they correct wrong meanings ("enemy ships" for enemies in the air), things with several names, places and hints that were in each other's place, and codes that were
  translated or cut off.
- Each row was found on at least one of the five discs that the port knows.

Some wrong menu words are pictures, so they are set anew in `made_words.cpp`: "Archivo Eliminado" (file deleted) for "Delete File", "Volver a Intenarlo", "Optionen Spreichern", "Si" without its accent,
"Rumble" on the GameCube, and the words that are English on the Xbox. The prototypes have English pictures in all languages, and most of them stay.

The disc always has the last word: a text without a correction stays as it is, none can become empty, and a word is set anew only if both its normal and its bright picture can be made. A mod's own
picture of such a word counts more, too.

The voices still say what they said, so a few lines of the films may differ from them.

## Not certain, or missing

- Nothing here was compared with the running original yet. It follows the code of Vexx Decompiled and the files of the game.
- It was tried with files of input (`--input`). Nobody has pressed the keys or a controller in the menus yet.
- Recorded input covered the inventory and Reia’s diary, including locked and unlocked entries, navigation and the text and listen prompts.
- The first level begins with 9 seconds of black, and then a scene. See [scenes.md](scenes.md).
- The options menu sends the value divided by 2600, and the port takes it as it is, so 1300 is half. How loud that is in the original was not
  checked.
- Game slots save played time. A wraith heart opens the save menu (`ingamesave`). The GameCube save reader has a synthetic test in `tests/saved_games_test.cpp`. There is no in-game import option.
- "Surround" sounds like stereo.
