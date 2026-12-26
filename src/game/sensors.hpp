// Invisible objects that measure where Vexx is, as a number from 0 to 1. Without graphics.
//
//   "ProximityMonitor"  a sphere as wide as its SCALE: 1 in the middle, 0 at its edge and outside of it. A connection (the event "CoCh")
//                       takes the number to another object: wraith hearts beat faster when he comes near.
//                       MINRADIUS  as near as this it is already 1        IGNOREHEIGHTDELTA  only the way along the ground counts
//                       INVERT  the other way round: 1 is far away
//   "LineMonitor"       a line from its place along its z axis, as long as its SCALE: 0 at the start, 1 at the end. It tells the number to
//                       the object that it has turned on last, a "CameraPath": the camera goes along with him.
// The rules follow PlayerProximityMonitor.cpp and PlayerLineMonitor.cpp of Vexx Decompiled.
#pragma once

#include "files/matrix.hpp"
#include "files/vector.hpp"

#include <algorithm>
#include <cstdint>

namespace vexxed {

struct SensorSettings {
  enum class Kind : std::uint8_t { None, Near, Along };
  Kind kind = Kind::None;
  float leastRadius = 0;
  bool ignoresHeight = false, isInverted = false;
};

// `width`: its size along x
inline float MeasureNearness(const SensorSettings& settings, const Vector& place, float width, const Vector& vexx) {
  using namespace vector_math;
  Vector way = place - vexx;
  if (settings.ignoresHeight)
    way[1] = 0;
  const float radius = width / 2, least = settings.leastRadius > radius ? 0 : settings.leastRadius, distance = Length(way);
  float near = 0;
  if (distance <= radius)
    near = radius > least ? std::min(1 - (distance - least) / (radius - least), 1.0f) : 1;
  return settings.isInverted ? 1 - near : near;
}

inline float MeasureAlong(const Matrix& place, const Vector& vexx) {
  using namespace vector_math;
  const Vector start{place[0][3], place[1][3], place[2][3]}, line{place[0][2], place[1][2], place[2][2]};
  const float square = Dot(line, line);
  return square > 0 ? std::clamp(Dot(vexx - start, line) / square, 0.0f, 1.0f) : 0;
}

} // namespace vexxed
