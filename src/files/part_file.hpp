// Reader for the container that fonts, models and other files of the game share.
//
// Format, all numbers big-endian: "SWAP", u32 number of parts, then 24 bytes for each part:
//   4 letters name, s32 parent, s32 next, s32 first child (-1: none), u32 offset, u32 size
// Parts that only group other parts have no data. The rules follow the Iff class of Vexx Decompiled.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

inline std::uint32_t Big32(const std::uint8_t* p) {
  return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}
inline std::uint16_t Big16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] << 8 | p[1]); }
inline float BigFloat(const std::uint8_t* p) { return std::bit_cast<float>(Big32(p)); }

struct Part {
  std::string name;
  int parent = -1; // always before the part itself
  const std::uint8_t* data = nullptr; // in the file; nothing for a group
  std::size_t size = 0;
};

// The parts point into `file`. Returns nothing, and a message in `error`, if the data is not valid.
std::optional<std::vector<Part>> ParseParts(const std::vector<std::uint8_t>& file, std::string& error);

// The first part with this name inside `parent`, or nothing.
const Part* FindPart(const std::vector<Part>& parts, int parent, std::string_view name);

// Turns a name like Y:\Data\Textures\a.tga, from the developers' computer, into the name on the disc,
// data\textures\a.tgax. Empty if that is not possible.
std::string NameOnDisc(const std::uint8_t* text, std::size_t size);

} // namespace vexxed
