// The picture turns to one colour and back, such as to black when Vexx goes through a door. Without graphics.
// The rules follow screen_flash.cpp of Vexx Decompiled.
#pragma once

#include "files/vector.hpp"

#include <vector>

namespace vexxed {

struct ScreenFlash {
  Vector color{};       // red, green and blue from 0 to 1
  float strength = 1;   // 0 changes nothing, 1 leaves nothing else to see
  float fadeIn = 0, hold = 0, fadeOut = 0; // seconds
  float radius = 0;     // if above 0: the farther the camera is from the position, the weaker
  Vector position{};
  float elapsed = 0;    // seconds

  bool IsOver() const { return elapsed >= fadeIn + hold + fadeOut; }
  float StrengthFrom(const Vector& camera) const; // how strong it is now
};

class ScreenFlashes {
public:
  void Start(const ScreenFlash& flash) { m_flashes.push_back(flash); }
  void Update(float seconds); // forgets those that are over
  const std::vector<ScreenFlash>& Get() const { return m_flashes; }

private:
  std::vector<ScreenFlash> m_flashes; // the oldest first
};

} // namespace vexxed
