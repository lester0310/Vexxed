// The texts of the discs name the buttons of a controller. While fingers play, these are shown instead: they say what a finger does, and
// explain the moves for which a thumb slides from one button to another. Without graphics.
#pragma once

#include "input/touch_controls.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

// `file`, `number`: of the text on the disc. `language`: see LevelLinks::Language. Returns "" if the text of the disc fits.
std::string TouchText(std::string_view file, int number, int language);
// The last two pages: enough when the lesson comes again, because Vexx fell
std::string ShortTouchText(const std::string& text);
std::string TapToStart(int language); // for the picture "Press Start" of the title screen

// The button to which the thumb slides from Crouch in the move that this text explains
std::optional<TouchButton> SlideIn(std::string_view file, int number);

} // namespace vexxed
