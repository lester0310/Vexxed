// Textures that move, such as water: several pictures shown one after another.
//
// A list of the pictures (.atlx) is in the container of part_file.hpp, inside FILE > MTRL > ATXT, all
// numbers big-endian: f32 pictures per second, s32 way of playing (2: again and again, in every file of
// the game), s32 number of pictures, s32 length and text of the name, then the same for each picture.
// The rules follow CBaseTexture in material_manager.cpp of Vexx Decompiled.
#pragma once

#include "texture.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct FilmList {
  float picturesPerSecond = 0;
  std::vector<std::string> names; // of the textures on the disc

  // Returns nothing, and a message in `error`, if the data is not a valid list.
  static std::optional<FilmList> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

// A texture of a model: one picture, or several that take turns.
struct Film {
  std::vector<Texture> pictures; // at least one
  float picturesPerSecond = 0;

  const Texture& At(float seconds) const;
};

} // namespace vexxed
