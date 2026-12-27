// Brings the files of the PlayStation 2 and Xbox discs into the form of the GameCube, which the rest of Vexxed reads.
//
// Most files differ only in the order of the bytes: the others are little-endian, and their part files (part_file.hpp) begin
// with the number of parts instead of SWAP, and have each name backwards. What a graphics chip reads itself is different:
//
// Xbox
//   .tgax, .bmp, .bmpx  the head of texture.hpp, but the formats 41, 42 (32 bits), 48 (DXT1), 50 (DXT3) and 53 (two signed bytes: a distortion).
//          Pictures without compression are in Z-order.
//   .mtf   VBFS > VBUF: u32 3 (0), u32 36 (28), u32 count, then the vertices: f32 position x 3, normal (11, 11 and 10 bits), colour (blue
//          first), f32 u, v for both textures (for one). GEOM: INFO s32 material, u32 which VBUF; PBUF u32 size, then commands for the
//          chip: triangle strips with the numbers of the vertices.
//   .atf   VRTS: u32 number of lists, u32 size of a vertex (27) for each, u32 1, u32 start and u32 0 for each, u32 size, the vertices:
//          s16 position x 3 (1024 is 1), normal as above, f32 u, v, s16 x 3: -96 + 3 * place in the list of bones
//          (from place 19 on: 3 more, because the chip needs those numbers), u8 x 3 weights
//          DLST: u32 count, u32 start and u32 size for each, u32 0, u32 size, the commands
//          MTRX: u16 count, u16 0, the numbers of the bones. SUBC: u32 count, then u32 bones, u32 first bone in MTRX, u32 DLST
//          CNKS: u32 count, then u32 list in VRTS, u32 material, u32, u32 number of SUBC, u32 first SUBC
//          MORP > TGTS: as on the GameCube, but with the numbers of pieces. TDAT: f32 version 2.4, u32 12, then u32 1, u32 start and
//          u32 0 for each target, u32 size, then f32 x 3 for each vertex of the last list in VRTS: how far it moves
// PlayStation 2
//   docs/notes/ps2-discs.md
//
// The links in .atr and .ati that are only for the console of the disc are marked as those of the GameCube (see links.cpp).
#pragma once

#include "console.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

// `name`: of the file, because pictures have no mark. Files that are the same everywhere come back as they are.
// Returns nothing, and a message in `error`, if the file is damaged or of a kind that is not known.
std::optional<std::vector<std::uint8_t>> ToGameCube(Console console, std::string_view name, std::vector<std::uint8_t> file, std::string& error);

// For the files of the inner archives, whose names are not known: an ending for ToGameCube, or nothing if the contents do not show it.
std::string_view GuessEnding(const std::vector<std::uint8_t>& file);

} // namespace vexxed
