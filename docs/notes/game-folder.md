# The game's files for an installed Vexxed

Vexxed reads the game from the player's own disc image, or from a folder with six files of it. An installer can make this folder, so the image is not
needed afterwards. `src/files/game_disc.cpp` reads both.

## Which one is used

1. The path on the command line: `vexxed "/path/to/image.rvz"` or `vexxed "/path/to/folder"`.
2. Without a path, the folder `game` in Vexxed's data folder, if `supertree0.tre` is in it.
3. Otherwise the window stays empty.

| System | Folder |
|---|---|
| Windows | `%APPDATA%\Vexxed\Vexxed\game\` |
| macOS | `~/Library/Application Support/Vexxed/Vexxed/game/` |
| Linux | `${XDG_DATA_HOME:-~/.local/share}/Vexxed/Vexxed/game/` |

The data folder is that of `SDL_GetPrefPath("Vexxed", "Vexxed")`. `saves`, `settings.txt`, `words` and `mods` are next to `game`. They belong to the
player: an installer must never delete or overwrite them.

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

## Not certain, or missing

- Vexxed does not check in a folder that the files are from the European version. The installer must check the disc.
- Vexxed has no installer of its own, and `vexxed-files extract` makes loose files, not this folder.
- Only tried on macOS, with a folder made as described here: the title, a level, a movie, and a level that loads behind a rift.
