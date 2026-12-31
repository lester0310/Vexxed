#pragma once

#include "input/camera_input.hpp"
#include "input/touch_controls.hpp"
#include "menu/loading_screen.hpp"
#include "player/vexx.hpp"
#include "video/frame_times.hpp"

#include <string>

namespace vexxed {

// On a phone, the numbers are in the letters of the game: how many pictures a second, next to Pause or beside the page with the settings,
// and `showsAll` the table below what Vexx has. False: this is no phone, or there are no letters.
bool DrawPhoneNumbers(const FrameTimes& times, const LoadingScreen* writing, const TouchControls& touch, bool showsAll, bool hasPage);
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
