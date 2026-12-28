// Reader for the game's textures (.tgax).
//
// Format, all numbers big-endian. A header of 32 bytes, then the pixels:
//   0x08 s32 size of the pixels    0x0C s32 size of the palette (0 in every texture of the game)
//   0x10 s16 width                 0x12 s16 height
//   0x1D s8  format                0x1F s8  number of mip levels, 0 if there is no table of levels
// With levels, the pixels start with a table: s32 offset, s16 width, s16 height for each level.
// The pixels are in the GameCube's own layout, ready for GX. The rules follow x_bitmap.cpp and
// GC_VRAM.cpp of Vexx Decompiled.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct TextureObjects; // see video/picture.cpp

struct Texture {
  // The values are those of GXTexFmt.
  enum class Format : std::uint8_t { I4 = 0, I8 = 1, RGBA8 = 6, CMPR = 14 };

  Format format = Format::RGBA8;
  std::uint16_t width = 0;
  std::uint16_t height = 0;
  std::uint32_t levels = 1;         // sizes of the picture, each half as large as the one before
  std::vector<std::uint8_t> pixels; // all levels, largest first, without gaps
  // How drawing knows this texture, made when it is first drawn. Whoever changes `pixels` after that without
  // changing their place in memory must reset it.
  mutable std::shared_ptr<TextureObjects> drawn{};
  bool isRewritten = false; // the graphics chip writes into it, see video/live_picture.hpp

  // Returns nothing, and a message in `error`, if the data is not a valid texture.
  static std::optional<Texture> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

// Size in bytes of one level. GameCube textures are stored in blocks, so small ones are rounded up.
std::size_t TextureLevelSize(Texture::Format format, std::uint32_t width, std::uint32_t height);

} // namespace vexxed
