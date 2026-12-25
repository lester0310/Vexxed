// Draws a texture as a flat picture.
#pragma once

#include "files/texture.hpp"

namespace vexxed {

// The size of the game's screen. Aurora scales it to the window.
constexpr float kScreenWidth = 640.0f;
constexpr float kScreenHeight = 480.0f;

struct Rectangle {
  float left, top, right, bottom;
};

// The largest place in the middle of the screen that keeps the picture's shape.
Rectangle FitOnScreen(const Texture& texture);

// `texture` must stay in memory until the frame has been drawn.
void DrawPicture(const Texture& texture, const Rectangle& place);

} // namespace vexxed
