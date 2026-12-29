#pragma once

#include "input/camera_input.hpp"
#include "player/vexx.hpp"
#include "video/frame_times.hpp"

#include <string>

namespace vexxed {

// Only how many pictures a second
void DrawRate(const FrameTimes& times);
// What each part of a frame costs, on top of the picture.
void DrawTimes(const FrameTimes& times);
// Where Vexx stands, to start there again with --level and --from. For screenshots of what is wrong.
void DrawPosition(const Vexx& vexx, const std::string& level);
// Warns when the active controller disconnects, until it reconnects or the player presses another input.
void DrawControllerUnplugged(bool& visible, bool unplugged, bool hasController, bool anyInput, int language);

// The benchmark: Vexx always runs the same way, so that two measurements can be compared.
constexpr long kBenchmarkStart = 120; // the first frames load textures and are not measured
constexpr float kBenchmarkStep = 1 / 60.0f;

CameraControls BenchmarkControls(long frame);

} // namespace vexxed
