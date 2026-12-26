// Simple cameras: one that looks at something from outside, and one that is in the middle of it.
#pragma once

#include "files/matrix.hpp"

#include <dolphin/mtx.h>

#include <array>

namespace vexxed {

// Shows the box between two corners in the middle of the screen, as large as fits, turned around its
// vertical axis. Writes the matrix from the model to the camera to `view`. What is outside of the box can be
// seen up to `farther` times its size behind it.
void SetUpCamera(const std::array<float, 3>& low, const std::array<float, 3>& high, float degrees, Mtx view,
                 float farther = 1);

// Uses a matrix from the level to the camera, such as that of FlyingCamera, and also writes it to `view`.
// Nothing is seen beyond `farthest`, or closer than `nearest`.
// `fieldOfView`: degrees from the top to the bottom of the picture
void SetUpInnerCamera(const Matrix& matrix, float farthest, Mtx view, float fieldOfView = 60, float nearest = 0.2f);

} // namespace vexxed
