// Draws the finished picture of a level again, changed.
#pragma once

#include "game/picture_effects.hpp"

namespace vexxed {

// Changes all that has been drawn so far. `passed`: seconds since the last frame
// `hasBlur`: false leaves out the blur and the traces, but not the waves of water.
// `bloom`: 0 off, 1 low, 2 high additive highlight glow.
void DrawPictureEffects(const PictureEffects& effects, float passed, bool hasBlur = true, int bloom = 0);

} // namespace vexxed
