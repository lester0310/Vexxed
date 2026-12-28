# Movies

How Vexxed plays the movies of the game, and which level plays which. The file format is described in
`src/movies/movie_file.hpp`, the pictures in `src/movies/movie_picture.hpp`.

## The files

The movies are not in the `.tre` archive but on the disc itself, in `Data/Videos`. They are THP files, the usual format of the
GameCube: each picture is a JPEG picture of its own, followed by its sound. All have 640 x 480 pixels, 25 pictures a second, and
sound with two channels and 32000 samples a second.

| File | Length | Tracks | What it is |
|---|---|---|---|
| `Open-p.thp` | 45.08 s | 1 | Golden signs that float behind the title screen; the logo is not in it |
| `Attr-g-p.thp` | 60.04 s | 1 | Scenes of the game, when nobody presses a button at the title screen |
| `Cine1-ep.thp` | 125.64 s | 5 | The story before a new game |
| `Cine2-ep.thp` | 127.32 s | 5 | The story in the middle |
| `Cine3-ep.thp` | 109.04 s | 5 | The end |

- The tracks are the languages: 0 English, 1 German, 2 French, 3 Italian, 4 Spanish. The original writes this order into its
  settings in `CJinxedGame::Begin`, and always takes track 0 if the file name has `ATTR` or `OPEN` in it (`CVexxGameSettings::Value`, a name from Vexx Decompiled).
- The sound is 0.04 to 0.11 seconds longer than the pictures. Both programs end with the pictures.
- The pictures differ from JPEG files in two ways: there is no zero after a byte 0xFF, and where the header tells of marks between
  the rows, only the rest of a byte is left out. `Cine2-ep.thp` does not even have that.

## Other consoles

Only the movies of the GameCube play, because the port has a decoder for one format, THP, and looks only for `.thp` files
(`ListMovies`). The other consoles have the movies in their own formats, seen in the images at hand:

| Console | Files | Pictures | Sound |
|---|---|---|---|
| PlayStation 2 | `DATA/VIDEOS/*.PSS`, one file for each language | MPEG-2, 640 x 448 | A stream of Sony's own, which begins with `SShd`; not decoded yet |
| Xbox (prototype) | `data/videos/*.xmv`, English only | WMV2, 640 x 480 | PCM, as `ffprobe` reads it |

To play them, the port needs a decoder for MPEG-2 and one for WMV2 (FFmpeg has both), readers for the two containers and the sound of
the PlayStation 2, and the names of the movies of those discs.

## The parts

| Part | What it does |
|---|---|
| `src/movies/movies.*` | Finds a movie and its language, and starts it |
| `src/movies/movie_player.*` | Plays it: sound into the mixer, the right picture at each moment, whether it has ended or was skipped |
| `src/movies/movie_file.*`, `movie_picture.*` | Read the file and decode it |
| `src/movies/movie_screen.*` | Draws the picture |
| `src/audio/sound_queue.*` | The place in the mixer for sound that is made while it plays |

```bash
./build/release/vexxed orig/rom.rvz --movie Cine1 --language German
./build/release/vexxed-files orig/rom.rvz movies          # lists them; "movies check" also decodes everything
```

The pictures follow the sound card. Half a second of sound is read ahead. One picture takes 0.6 to 0.9 ms to decode on an Apple M6,
one core, and 0.02 ms to read. A picture that would come too late is left out.

The colors follow the usual rules of JPEG files with all values from 0 to 255, like the numbers in `thp_draw.cpp`; a color counts
for 2 x 2 pixels without a soft change between them, like there.

## Which level plays which movie

The links of the levels do it (see [links](links.md)). In the files in `data\levels\frontend`:

| Level | Movie | When it has ended | When a button is pressed |
|---|---|---|---|
| `intro` | `Open-p.thp` | Nothing by itself, but a timer goes to `attractmode` after 45 s | Start: it seems that the title comes at once, and the next time it goes on to `memorycard\initialspacecheck` |
| `attractmode` | `Attr-g-p.thp` | After 0.5 s to `intro` | Several, also Start: to `intro` |
| `openingcinema` | `Cine1-ep.thp` | `world4\final\training\training_level` | Start: the same |
| `midgamecinema` | `Cine2-ep.thp` | `world4\gate_beta` | Start: the same, after 0.28 s |
| `endgamecinema` | `Cine3-ep.thp` | `endcredits` | Start: the same, after 0.25 s |

- When a link in the game leads to a level in `frontend`, Vexx's level ends and the menus take over (`Menus::LeaveWorldFor`). So the films in the middle and
  at the end play. Without the menus (`--level` alone) the port says that the level cannot be opened, and Vexx stays.
- **The credits** (`endcredits`): an object with the code `Text Iterator` hands out the texts of `credits1.txm` and so on (`src/menu/text_iterator.hpp`, after
  `TextIterator.cpp`). A link sends it the name `Next`, and it answers `More` or `Done`. The columns ask it with `Set` and `Set+1` to `Set+3`. `TIC` 4 is the
  step from one group to the next. The special case 5 gives 1 second for every 20 letters. Seen for 400 seconds; not compared with the running original.
- What leads there: `memorycard\newgame` and `memorycard\loadgame` to `openingcinema`; `world4\final\gate_cinema` to `midgamecinema`;
  `world6\final\level3\endgamefinal` to `endgamecinema`; `legalscreen` and `huds\death_transition` to `intro`; `intro` and
  `memorycard\mainmenu` to `attractmode`.
- `extras` and `strategyguide` name `LOW_2.wmv` and `CompEdge.wmv`, which are not on this disc. `cinemavexx` has no movie: it only has
  an actor, `Cinema_Vexx`.
- The event `VidStr.`: `A` 0 plays the movie `VN` with the volume `V`, or goes on after a pause if there is no name; 1 stops it; 2 pauses
  it (`CVideoStreamLinkEvent::Apply`). The volume counts twice: `V` 0.5 is a quarter. All movies on the disc have 1.
- The cause `VidStr` means: the movie has ended. A movie that `A` 1 stops counts as ended, too (`CStreamingVideoManager::Stop`), so
  the levels switch the button off or let it lead to the same place. An empty `VN` is any movie.
- Each level names two movies: one for each television standard. The condition `lc_lang` chooses with `V`: 1 is NTSC (`.wmv`, probably left over
  from the Xbox version), 2 is PAL (`.thp`). `CHostInfo::VideoSignal` always says PAL here.
- The button of the three stories is only Start: number 23 in `CoBu`, which `lbl_80262D7C` turns into the Start button.
- In `intro` the movie lies behind the menu's objects, and an actor `IntroMoviePanel` stands in the level.

In Vexxed, Enter and Space skip a movie, too. The [menus](menus.md) play them with these links.

## For the menus and the levels

```cpp
auto movie = vexxed::OpenMovie(disc, "Cine1", vexxed::Language::English, &mixer, 1, error); // also with the name in a link
// In each frame:
if (controls.confirm)
  movie->Skip();
movie->Update(seconds);
vexxed::DrawMovie(*movie); // or movie->Picture(), a texture like any other
if (movie->Now() != vexxed::MoviePlayer::State::Playing) // Finished or Skipped
  ...
```

The disc and the mixer must live longer than the movie. One mixer plays one movie at a time.

## Not certain, or missing

- Nothing was compared with the running original, neither the colors nor the moment when a movie ends.
- Which language belongs to which track was read in the code, not heard.
- How the original draws the movie under the menu of `intro` was not read completely. `DrawMovie` fills the whole screen, so the menu
  has to be drawn after it.
- The original's volume for a pause or a fade does not exist in the port; the mixer fades within 5 ms.
- The three stories have black bars inside their 4:3 pictures. In a wide window there is black on all four sides, as on the
  GameCube with a wide television.
- The player was tested in real time with an output of SDL that makes no sound, not with a real sound card.
