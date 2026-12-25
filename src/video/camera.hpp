// Simple cameras: one that looks at something from outside, and one that stands somewhere.
#pragma once

#include <dolphin/mtx.h>

#include <array>

namespace vexxed {

// Shows the box between two corners in the middle of the screen, as large as fits, turned around its
// vertical axis. Writes the matrix from the model to the camera to `view`. What is outside of the box can be
// seen up to `farther` times its size behind it.
void SetUpCamera(const std::array<float, 3>& low, const std::array<float, 3>& high, float degrees, Mtx view,
                 float farther = 1);

// Looks from this place in this direction around the vertical axis: 0 towards larger z, 90 towards larger x.
void SetUpStandingCamera(const std::array<float, 3>& eye, float degrees, Mtx view);

} // namespace vexxed
