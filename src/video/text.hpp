// Draws text in one of the game's fonts.
#pragma once

#include "files/font.hpp"
#include "files/texture.hpp"

#include <cstdint>
#include <string_view>

namespace vexxed {

struct Color {
  std::uint8_t red, green, blue, alpha;
};

struct TextStyle {
  float scale = 1.0f;
  Color upper{255, 255, 255, 255}; // each letter fades from this color at the top
  Color lower{255, 255, 255, 255}; // to this one at the bottom
  float scaleDown = 0; // of the height, if it is not `scale`
};

// `x` and `y` are the top left corner of the text. `texture` is the font's texture and must stay in
// memory until the frame has been drawn.
void PrintText(const Font& font, const Texture& texture, std::string_view text, float x, float y, const TextStyle& style = {});

} // namespace vexxed
