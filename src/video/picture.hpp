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

// Makes the units of the screen above count for what is drawn next, on top of what is already there.
void SetUpFlatDrawing();

// Selects a texture. It must stay in memory until the frame has been drawn.
void UseTexture(const Texture& texture);

// The same for one of the graphics chip's eight texture places. `repeat`: the texture continues outside its edges.
void UseTexture(const Texture& texture, int place, bool repeat);

// The largest place in the middle of the screen that keeps the picture's shape.
Rectangle FitOnScreen(const Texture& texture);

// `texture` must stay in memory until the frame has been drawn.
void DrawPicture(const Texture& texture, const Rectangle& place);

} // namespace vexxed
