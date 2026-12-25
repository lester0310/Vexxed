// A simple camera for looking at one model.
#pragma once

#include <dolphin/mtx.h>

#include <array>

namespace vexxed {

// Shows the box between two corners in the middle of the screen, as large as fits, turned around its
// vertical axis. Writes the matrix from the model to the camera to `view`.
void SetUpCamera(const std::array<float, 3>& low, const std::array<float, 3>& high, float degrees, Mtx view);

} // namespace vexxed
