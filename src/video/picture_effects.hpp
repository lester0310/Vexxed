// Draws the finished picture of a level again, changed.
#pragma once

#include "game/picture_effects.hpp"

namespace vexxed {

// Changes all that has been drawn so far. `passed`: seconds since the last frame
// `hasBlur`: false leaves out the blur and the traces, but not the waves of water.
void DrawPictureEffects(const PictureEffects& effects, float passed, bool hasBlur = true);

// Copies all that has been drawn so far. What is drawn next, in triangles or quads with places and picture places, shows it,
// multiplied by `color`.
void UseFinishedPicture(const Vector& color, std::uint8_t opacity);

} // namespace vexxed
