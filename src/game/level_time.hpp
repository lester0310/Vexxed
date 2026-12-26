// How fast time runs in a level: links slow it down, for example while a big blow lands. Without graphics.
// The rules follow CLevel::Update and CTimeWarpLinkEvent of Vexx Decompiled.
#pragma once

#include "files/links.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

class LevelTime {
public:
  // The event "TimeWarp": `D` seconds of the real time (below 0: until the next event, 0: as usual), `O` the speed.
  // `C` is the speed of a second group of objects. TODO: which objects are in it; in nearly all events it is 1.
  void Start(const LinkParameters& values) {
    const auto read = [&](const char* name) {
      const double value = values.Number(name);
      return std::isfinite(value) && std::fabs(value) < 1e6 ? static_cast<float>(value) : 0.0f;
    };
    m_left = read("d");
    m_speed = std::max(read("o"), 0.0f);
  }
  // Once a frame, with the real time. Returns how much time passes in the level.
  float Advance(float seconds) {
    if (m_left == 0)
      return seconds;
    if (m_left > 0)
      m_left = std::max(m_left - seconds, 0.0f);
    m_lost += seconds * (1 - m_speed);
    return seconds * m_speed;
  }
  float Lost() const { return m_lost; } // by how much the level is behind the real time
  bool IsChanged() const { return m_left != 0; }

private:
  float m_left = 0, m_speed = 1, m_lost = 0;
};

} // namespace vexxed
