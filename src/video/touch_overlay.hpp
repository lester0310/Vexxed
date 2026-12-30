// Draws the buttons and the stick for fingers. The pictures on them are made here, so they need no words and no files.
#pragma once

#include "input/touch_controls.hpp"

namespace vexxed {

// On top of everything else. Nothing if they are hidden.
void DrawTouchControls(const TouchControls& touch);

} // namespace vexxed
