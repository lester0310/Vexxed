#pragma once

#include "scene/scene.hpp"

#include "input/camera_input.hpp"

#include <dolphin/mtx.h>

namespace vexxed {

void UpdateHud(Scene& scene, float passed);
void FollowBars(Scene& scene, bool hasBars);
void UpdateStage(Scene& scene, const CameraControls& controls, float passed, float real, Mtx view);

} // namespace vexxed
