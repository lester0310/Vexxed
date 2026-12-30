// A finger on a menu, beside the buttons on the screen. The places are in the units of the screen, see input/touch_controls.hpp.
#pragma once

#include <cmath>

namespace vexxed {

struct MenuFinger {
  float startX = 0, startY = 0, x = 0, y = 0;
  bool begins = false, ends = false; // in this frame; a short tap can do both

  // A finger is never quite still. Until it goes farther than this, it is a tap.
  static constexpr float kStill = 14;
  bool IsStill() const { return std::hypot(x - startX, y - startY) <= kStill; }
};

} // namespace vexxed
