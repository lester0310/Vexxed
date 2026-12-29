// What is drawn in one frame: the level with its people and effects, or what was asked for on the command line.
#pragma once

#include "app/options.hpp"
#include "input/camera_input.hpp"
#include "scene/scene.hpp"

#include <dolphin/mtx.h>

namespace vexxed {

// The camera of a level without Vexx: over it, inside it, or flown by the player.
void SetUpLevelCamera(const Options& options, Scene& scene, float degrees, const CameraControls& controls, float passed, Mtx view);

// Runs and draws the frame. Returns by how much the whole picture is still to be brightened.
float DrawScene(const Options& options, Scene& scene, long frame, float seconds, const CameraControls& controls, float passed);

} // namespace vexxed
