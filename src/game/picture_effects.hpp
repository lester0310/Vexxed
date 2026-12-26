// What changes the finished picture of a level: waves under water, a blur while a shattersphere tells something, and traces of all that
// moves after the last blow against some enemies. Without graphics.
// The rules follow PostEffectLinkEvents.cpp and PostEffects.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"
#include "game/water_warp.hpp"

#include <optional>

namespace vexxed {

class PictureEffects {
public:
  static bool Handles(EventKind kind) {
    return kind == EventKind::WaterWarp || kind == EventKind::RadialBlur || kind == EventKind::MotionBlur || kind == EventKind::SuckHole;
  }
  // The events "PostWW", "PostRB", "PostMB" and "PostSH". One that starts ends the others, except with `gF` 1.
  void Handle(const LinkEvent& event) {
    const std::uint32_t actions = event.parameters.Bits("a");
    const bool starts = (actions & 1) != 0, ends = !starts && (actions & 2) != 0;
    if (starts && (event.parameters.Bits("gf") & 1) == 0) {
      if (event.kind != EventKind::WaterWarp)
        m_water.Stop();
      if (event.kind != EventKind::RadialBlur)
        m_blur.reset();
      if (event.kind != EventKind::MotionBlur)
        m_traces = 0;
    }
    if (event.kind == EventKind::WaterWarp)
      m_water.Handle(event.parameters);
    else if (event.kind == EventKind::RadialBlur && starts)
      m_blur = event.parameters.Color("c");
    else if (event.kind == EventKind::RadialBlur && ends)
      m_blur.reset();
    else if (event.kind == EventKind::MotionBlur && (starts || ends))
      m_traces = starts ? static_cast<float>(event.parameters.Number("al", 1)) : 0;
    // "PostSH", the picture that is sucked into a hole, draws nothing in the original for the GameCube (SuckHoleFullscreenEffect::Display).
  }
  void Update(float seconds) { m_water.Update(seconds); }

  const WaterWarp& Water() const { return m_water; }
  const std::optional<Vector>& Blur() const { return m_blur; } // its color
  // How strong the last picture still is in the next one, 60 times a second. 0: there are no traces.
  float Traces() const { return m_traces; }

private:
  WaterWarp m_water;
  std::optional<Vector> m_blur;
  float m_traces = 0;
};

} // namespace vexxed
