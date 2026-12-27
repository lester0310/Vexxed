// Draws the finished picture of a level again, changed.
#pragma once

#include "game/picture_effects.hpp"

namespace vexxed {

// Changes all that has been drawn so far. `passed`: seconds since the last frame
// `hasBlur`: false leaves out the blur and the traces, but not the waves of water.
void DrawPictureEffects(const PictureEffects& effects, float passed, bool hasBlur = true);

} // namespace vexxed
