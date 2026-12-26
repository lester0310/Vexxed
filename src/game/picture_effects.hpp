// What changes the finished picture of a level: waves under water, and a blur while a shattersphere tells something. Without graphics.
// The rules follow PostEffectLinkEvents.cpp and PostEffects.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"
#include "game/water_warp.hpp"

#include <optional>

namespace vexxed {

class PictureEffects {
public:
  // The events "PostWW" and "PostRB". One that starts ends the others, except with `gF` 1.
  void Handle(const LinkEvent& event) {
    const bool isWater = event.kind == EventKind::WaterWarp;
    const std::uint32_t actions = event.parameters.Bits("a");
    if ((actions & 1) != 0 && (event.parameters.Bits("gf") & 1) == 0) {
      if (isWater)
        m_blur.reset();
      else
        m_water.Stop();
    }
    if (isWater)
      m_water.Handle(event.parameters);
    else if ((actions & 1) != 0)
      m_blur = event.parameters.Color("c");
    else if ((actions & 2) != 0)
      m_blur.reset();
  }
  void Update(float seconds) { m_water.Update(seconds); }

  const WaterWarp& Water() const { return m_water; }
  const std::optional<Vector>& Blur() const { return m_blur; } // its color

private:
  WaterWarp m_water;
  std::optional<Vector> m_blur;
};

} // namespace vexxed
