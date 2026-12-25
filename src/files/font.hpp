// Reader for the game's fonts (.fnt).
//
// Format, all numbers big-endian: "SWAP", u32 number of parts, then 24 bytes for each part:
//   4 letters name, 3 x s32 links between the parts, u32 offset, u32 size
// The parts used here:
//   WDHT  f32 width, f32 height of each letter
//   UV    f32 left, top, right, bottom of each letter in the texture, from 0 to 1
//   Txtr  the name of the texture on the developers' computer
// The rules for letters follow CFont in font.cpp of Vexx Decompiled.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct Font {
  struct Letter {
    float width, height;
    float left, top, right, bottom;
  };

  std::vector<Letter> letters;
  std::string textureName; // as in the archive

  // Returns nothing, and a message in `error`, if the data is not a valid font.
  static std::optional<Font> Parse(const std::vector<std::uint8_t>& file, std::string& error);

  // Letters that the font does not have become a question mark.
  const Letter& Get(char letter) const;
  float LineHeight() const { return Get('A').height; }
  // Width of the widest line.
  float Width(std::string_view text) const;
  // Puts line breaks between words, so that no line is wider than `width` if possible.
  std::string Wrap(std::string_view text, float width) const;
};

} // namespace vexxed
