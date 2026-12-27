#pragma once

#include "playback.hpp"

namespace vexxed::explorer {

struct Viewport {
  // Fraction of the main window.
  float x, y, width, height;
  float aspect;
  bool wire, bones;
  Vector background;

  void Draw(const Preview& preview, const Framing& framing, const Orbit& camera, float seconds,
            const Playback* playback = nullptr) const;
};

} // namespace vexxed::explorer
