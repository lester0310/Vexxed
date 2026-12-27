# What the PlayStation 2 discs contain

The GameCube disc has several maps that are incomplete or that none of its doors lead to. On 2026-12-25 three PS2 discs were searched for them. No file of
a disc is part of this project. Everything below was read from the files; nothing was compared with a running PS2.

| Disc | Program | Files | Names known |
|---|---|---|---|
| Prototype, 2 November 2002 | `XXXX_123.45`, with symbols | 11,095 | 9,311 |
| Demo, 8 December 2002 | `VEXXDEMO.ELF`, no symbols | 2,819 | 2,752 |
| Final European game, February 2003 | `SLES_504.81`, no symbols | 11,386 | 9,531 |

## Maps that the GameCube game does not use

Three of them are normal levels of the final PS2 game, which has its own versions. This was read from the doors (`Level` events) of
the final European disc:

| Map | Doors on the PS2 | Doors on the GameCube |
|---|---|---|
| `pyramid_belowps2` | from `world3_ext` and `escher_1` to `escher_6`; `pyramid_below` is not on the disc | the same places lead to `pyramid_below` |
| `temple_ps2` | from `ac3`, which also has one to `temple` | `ac3` leads to `temple` |
| `hallofheroes_ps2` | from `ac1` | `ac1` leads to `hallofheroes` |

No level was found that leads to `maproom`, `igloo_inside_bak` or `w6_minigame_fighthar`. **Open:** whether a menu or the program itself can open
them.

| Map | GameCube | PS2 | In the port |
|---|---|---|---|
| `maproom` | list of objects only | complete ground on the final disc; 14 of its textures were not found on any disc | opens. The islands of the game stand in it as small models, white without those textures |
| `pyramid_belowps2` | objects only | ground on the final disc | opens |
| `temple_ps2`, `hallofheroes_ps2` | no (it has `temple`, `hallofheroes`) | prototype and final disc | open. One of the hall's paintings is a model with a skeleton, and those are not converted |
| `ps2_demoscreen` | only the type | objects on the demo; its ground is empty | nothing to see: it consists of menu texts, which the port does not draw in levels |
| `demolevel_features` | no | demo | opens: a picture with colour bars |
| `igloo_inside_bak` | objects only | objects only | the walls are missing everywhere |

They were opened with a preview build that takes converted files from a folder. Since then the port
reads the PS2 discs themselves: see [discs.md](discs.md).

## Only in the prototype

542 files with a known name are on neither the final PS2 disc nor the GameCube disc, also not under another name. The most interesting:

- Two creatures that are on no other disc: **Snuffles** (`creatures\snuffles`, a normal and an evil one, which suck and blow) and **Tick Tok**
  (`creatures\tiktoks`, also in two versions), with models, animations and skins.
- A clock statue with a hammer (`devices\clockstatue`), a minigame `glassdome`, and switches and lights for a map room of world 5.

## Formats

The files are the same as on the GameCube except for these differences:

- **Archives, compiled texts:** little-endian. The rules are otherwise those of `tree_archive.hpp` and `compiled_text.hpp`.
- **Models (`.mtf`):** the parts of `part_file.hpp`, without the word `SWAP` in front, with each name written backwards. The
  collision and the materials are the same. The visible shape is different: `PKTS` has packets for the vector unit (VIF codes),
  and each `GEOM` says with `OFFS` and `SIZE` which are its own. A packet has a head, then three lists that share the memory in
  steps of 3: texture coordinates (2 floats), normals (3 floats, 1.0) and positions (3 floats, slot). The lowest byte of each
  number of a normal is the colour of the vertex. Then come triangles, 3 bytes each, that name **slots**. Slots keep their vertex
  until another packet of the same `GEOM` replaces it, so a triangle may use vertices of an earlier packet. The triangles turn the
  other way round than those of the GameCube.
- **Textures (`.tgax`):** head of 32 bytes (u32 size of the pixels at 8, u32 size of the palette at 12, u16 width and height at 16,
  number of levels at 31), then 4 bits for each pixel and a palette of 16 colours, or 8 bits and 256 colours. The pixels are in the order in which the
  graphics chip stores them when they are sent as pixels of 32 bits. Alpha 128 is opaque.
- **Triangles** of `.mtf` turn the other way round. On the demo only about half of them do, so the normals of their corners decide.
- **Colours of vertices** have the same numbers as on the GameCube, but alpha 128 is opaque. The levels are darker or plainer than on
  the GameCube, because they have no baked light in textures, only in these colours.
- **Models with a skeleton (`.atf`):** the skeleton and materials are the same. The skin is made of shares, each for a few bones:
  - `SKIN`: u32 number of blocks, then the blocks. `SINF` says where they are: a table of pairs (u16 count, u16 first block)
    from 8 on, its size at 4, and at the end the offset of each block, counted from 16.
  - A block: u16 number of shares, u16 first share, then the shares. A share: u32 VIF code (`0x6C......` begins a new group,
    `0x99999999` continues the one before), u32 16, u32 number of vertices with one bone, u16 number with several, u16 `0x1234`.
  - A vertex with one bone: f32 position x 3, u32 slot, u16 `0x80`, u16 bone * 4, normal. With several: u8 slot, u8 bone * 4 x 3,
    position, u8 `0x80`, u8 weight x 3 (255 is 1), normal.
  - `CTRL`: packets with the texture coordinates of a group in order, then triangles that name slots. They do not turn the other way
    round, unlike those of `.mtf`. `CNKS`: u32 count, then 6 numbers: groups, first group, material, 0, and two for `SUBC`.
  - The prototype of November has all vertices in the second form, with bones through `MTRX` and `SUBC`, and u32 `0x12345678`.
  - `TDAT` 3.1 is the form of the GameCube. In 3.0 the unused number comes before the 3 floats.
- **Sounds:** PS ADPCM with a `VAGp` head. The music is the same recording as on the GameCube.
- **Movies (`.PSS`):** not decoded.

## For Vexx Decompiled

- The program of the prototype is the same file that the project already uses for names (same SHA-1), so there is nothing new in it.
- Two of its sections are not used there yet: `.relmain` (101,924 relocations: exactly which function uses which other
  function and variable) and `.mwcats` (address and size of 11,894 functions; those of the libraries seem to be the ones that
  it lacks). They could confirm names where the comparison of code alone is not certain.
- The final PS2 program is closer in time to the GameCube one. Of 12,653 functions of the prototype, 3,279 are found in it at one
  place only and 5,551 at several places, when addresses are ignored; 3,823 changed or are gone. So names can be carried over to it,
  and it can help with functions that changed after November.
