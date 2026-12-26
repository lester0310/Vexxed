// The picture while the camera is under water: tinted, and it moves like waves. Without graphics.
// The rules follow WaterWarpFullscreenEffect.cpp and water_warp.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <random>

namespace vexxed {

class WaterWarp {
public:
  static constexpr std::size_t kSide = 4;       // points of the grid in each direction
  static constexpr float kFarthest = 0.03f; // how far a point moves, as a part of the picture's size; so much is cut off at each edge

  // The event "PostWW"
  void Handle(const LinkParameters& values);
  void Stop() { m_isOn = false; }
  void Update(float seconds);

  bool IsOn() const { return m_isOn; }
  const Vector& Color() const { return m_color; } // the picture is multiplied by it
  // Which part of the picture is shown at a point of the grid, from 0 to 1
  std::array<float, 2> PartAt(std::size_t row, std::size_t column) const;

private:
  // Each point swings along a line that turns.
  struct Wave {
    float angle, turning; // radians, and radians a second
    float offset, speed, limit;
  };
  void Start();

  bool m_isOn = false;
  Vector m_color{1, 1, 1};
  std::array<Wave, kSide * kSide> m_waves{};
  std::minstd_rand m_random;
};

} // namespace vexxed
