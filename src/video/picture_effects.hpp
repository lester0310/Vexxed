// Draws the finished picture of a level again, changed.
#pragma once

#include "game/picture_effects.hpp"

namespace vexxed {

// Changes all that has been drawn so far. `passed`: seconds since the last frame
void DrawPictureEffects(const PictureEffects& effects, float passed);

} // namespace vexxed
