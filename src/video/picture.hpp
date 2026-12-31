// Draws a texture as a flat picture.
#pragma once

#include "files/texture.hpp"
#include "files/vector.hpp"

namespace vexxed {

// The size of the game's screen. Aurora scales it to the window.
constexpr float kScreenWidth = 640.0f;
constexpr float kScreenHeight = 480.0f;

// Fits the picture to the window. A wider window than 4:3 shows more of the level at both sides, without stretching;
// flat pictures and texts stay in the 4:3 part in the middle. A narrower one gets bars above and below. Call it before
// each frame.
void FitToWindow();
// False: the picture is always 4:3, as in the original, with bars at the sides of a wide window
// Width divided by height of the picture, with bars where the window has another shape; 0: that of the window, but not less than 4:3.
void SetPictureShape(float shape);
// How wide the whole screen is for the graphics chip: kScreenWidth, but for a shape that SetPictureShape asks for. The height is
// always kScreenHeight.
float ScreenColumns();
// What is drawn next can be anywhere on the screen.
void UseWholeScreen();
// From now on flat pictures and texts are only drawn between these two heights, as in a list that scrolls. 0 and kScreenHeight end it.
void ClipFlatDrawing(float top, float bottom);
// Width divided by height of what the camera shows: 4:3 or more.
float PictureShape();
// How much more a wide window shows at each side of the 4:3 part, in the units of the screen
float SideWidth();

struct Rectangle {
  float left, top, right, bottom;
};

// The whole window in the units of the screen, also what lies outside of the picture
Rectangle WindowOnScreen();

// Makes the units of the screen above count for what is drawn next, on top of what is already there.
void SetUpFlatDrawing();

// How sharp textures with several sizes are when they are seen from the side: 1 as in the original, 8 or 16 samples.
// Aurora must have started with the highest one.
void SetTextureSamples(int samples);

// Selects a texture. It must stay in memory until the frame has been drawn.
void UseTexture(const Texture& texture);

// The same for one of the graphics chip's eight texture places. `repeat`: the texture continues outside its edges.
// `sharper`: so many steps earlier than usual it takes the larger pictures of the texture.
void UseTexture(const Texture& texture, int place, bool repeat, float sharper = 0);

// The largest place in the middle of the screen that keeps the picture's shape.
Rectangle FitOnScreen(const Texture& texture);

// `texture` must stay in memory until the frame has been drawn.
void DrawPicture(const Texture& texture, const Rectangle& place);

// The same, but only a part of the picture (0, 0, 1, 1 is all of it), and less strong: `opacity` from 0 to 1. The picture is
// multiplied by `color`, red, green and blue from 0 to 1.
void DrawPicture(const Texture& texture, const Rectangle& place, const Rectangle& part, float opacity, const Vector& color = {1, 1, 1});
// The same, turned around the middle of `place`: `turn` in radians, clockwise on the screen.
void DrawTurnedPicture(const Texture& texture, const Rectangle& place, const Rectangle& part, float turn, float opacity, const Vector& color = {1, 1, 1});
// One color in a part of the screen. The numbers are as in DrawColor.
void DrawBox(const Vector& color, float strength, const Rectangle& place);
// Makes all that has been drawn so far brighter: 1 changes nothing, and more than 2 is not possible. Less than 1 does nothing.
void Brighten(float factor);

// What is drawn from now on lies in front of all that is there.
void ClearDepth();

// Covers the whole window. `color`: red, green and blue from 0 to 1. `strength`: 0 changes nothing, 1 leaves nothing else to see
void DrawColor(const Vector& color, float strength);

} // namespace vexxed
