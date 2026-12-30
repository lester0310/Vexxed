# The game's files for an installed Vexxed

The first-run screen is part of `vexxed`. No launcher, downloaded game files or separate installation command is needed.

## Startup

1. An explicit image or folder path takes precedence and bypasses setup for this run.
2. With no path, Vexxed checks the installation in `game`. For the European GameCube disc this includes all six file sizes, the archive table and the zeroed span.
3. If the installation is missing or incomplete, Vexxed opens its disc picker. Select the image or drop it on the window.
   Setup starts the game as soon as the disc is accepted.

| System | Folder |
|---|---|
| Windows | `%APPDATA%\Vexxed\Vexxed\game\` |
| Android | `/sdcard/Android/data/dev.vexxed.app/files/game/` |
| macOS | `~/Library/Application Support/Vexxed/Vexxed/game/` |
| Linux | `${XDG_DATA_HOME:-~/.local/share}/Vexxed/Vexxed/game/` |

The data folder is that of `SDL_GetPrefPath("Vexxed", "Vexxed")`. `saves`, `settings.txt`, `words` and `mods` are next to `game`. They belong to the
player: an installer must never delete or overwrite them.

## Other discs

Setup takes every Vexx disc image of the GameCube, PlayStation 2 or Xbox, including the November 2002 PlayStation 2 prototype
(`XXXX_123.45`). Setup warns that prototype support is experimental and continues extracting its files. The six files below are those of the European GameCube disc (`GJXP51`). From any other disc,
setup copies these, where the disc has them, with the same folders and letters:

| Disc | Files |
|---|---|
| GameCube, other regions (not tested) | `supertree0.tre`, `Data/Videos/*.thp` |
| PlayStation 2 | `STREE0.TRE` (on the demo `VEXX/STREE0.TRE`), `GAME.TXT`, `SYSTEM.CNF`, the movies `DATA/VIDEOS/CINE*`, `OPEN*` and `ATTR*.PSS` (on the demo `VEXX/ATTRACT.PSS`) |
| Xbox | `supertree0.tre` to `supertree2.tre`, `data/sound/sound0.tre`, `Game.txt`, the movies `data/videos/Cine*`, `Open*` and `Attr*.xmv` |

Where a PlayStation 2 movie exists for PAL and NTSC, only the PAL one is copied. The trailers for other games are left on the disc.
`files.txt`
in the folder lists what was copied, with the sizes. Every file in the archives is checked against its checksum. The private photo (see
below) was looked for in the file lists of the PlayStation 2 and Xbox images at hand, and none has it; setup blanks it wherever a list
has it. To install another disc, move `game` aside.

## The files

From the European GameCube version, `GJXP51`. The SHA-1 of the whole disc, not of an `.rvz` file, is `35f69444fd214b865752a7f8fa7dd351f24fc773`.
Folders and upper and lower case stay as on the disc.

| File | Bytes | SHA-1 |
|---|---|---|
| `supertree0.tre` | 740577544 | See below |
| `Data/Videos/Open-p.thp` | 24913760 | `c31076fc2db580c18c47d76d42590b54d5b2472b` |
| `Data/Videos/Attr-g-p.thp` | 42745536 | `37d5553f2d254dd0ee32636a869e2188b7cc3ba1` |
| `Data/Videos/Cine1-ep.thp` | 147872128 | `f37e761c693f3218bea3355daa035250d985f4dc` |
| `Data/Videos/Cine2-ep.thp` | 95433728 | `f892340ab2738801b0d0e511fce4f903227c5b2a` |
| `Data/Videos/Cine3-ep.thp` | 110793792 | `f68b36f439dcfef33396ea440edb295ac406fb4e` |

Together 1162336488 bytes. `supertree0.tre` stays one file; Vexxed reads inside it. Without a movie, Vexxed prints a warning and goes on.
Nothing else on the disc is needed.

## The private file

`supertree0.tre` has one private photo in it, left there by mistake. It must not be extracted, shown or named. While an installer copies the archive, it
writes zeros over it:

- All numbers are big-endian: `u32` count, then for each file `u32` offset, `u32` length, `u32` checksum of the name, `u32` checksum of the contents.
- It is the only entry whose name has the checksum `0x56531A03` or whose contents have `0x5A83176A`.
- Zeros go over `length` bytes from `offset`, counted from the start of the archive. The list and the size do not change. Vexxed skips this entry.
- So the copy has another checksum than the original. To check it, compare the size, then the CRC-32 of every other file with the list.

## Setup and recovery

For `GJXP51`, the installer reads the GameCube magic and disc ID, checks free space, and streams the unpacked disc through nod for SHA-1.
A disc hash mismatch warns the player but allows extraction. Wrong IDs, unexpected archive layouts, failed entry CRCs and
incorrect movie checksums stop setup. The installer checks each staged file before it publishes the folder.

Cancel returns to disc selection and removes only the staging directory created by this run. First-run setup leaves an existing folder alone. **Options → Change Disc** stages a new copy and backs up saves in `backups` before replacing the installed game. If an interrupted install left a stale `game.partial`, first make sure no setup is running and move that directory aside.
For an incomplete installation, move only `game` aside and restart Vexxed. Leave the neighboring saves, mods, words and settings alone.

## Testing

`installer_test` runs synthetic checks with CTest. To exercise cancellation, installation and detection with your own verified
disc, run `./build/release/installer_test orig/rom.rvz`. It creates a temporary destination. The first-run window, launch from
the installed folder and movie startup have been exercised on macOS with an RVZ. On Ubuntu 26.10, the tester selected a disc image in the AppImage setup window and played the game successfully.
Relaunching without the image on Linux and installing from a disc on Windows still need verification.
