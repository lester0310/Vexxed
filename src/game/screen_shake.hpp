// The picture shakes, for example when something heavy lands. Without graphics.
// The rules follow CScreenShake in ScreenShake.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"
#include "files/vector.hpp"

#include <functional>
#include <vector>

namespace vexxed {

class ScreenShakes {
public:
  struct Shift {
    float right = 0, up = 0;
  };
  using Random = std::function<float(float low, float high)>;

  // The event "Screen shake" of an object at this place
  void Start(const LinkParameters& values, const Vector& position, const Random& random);
  // Once a frame. How far to move the point at which the camera looks, in units of the level
  Shift Update(float seconds, const Vector& camera, const Random& random);
  bool IsEmpty() const { return m_shakes.empty(); }

private:
  struct Axis {
    bool isUsed = false;
    float now = 0, limit = 0, speed = 0.1f;
  };
  struct Shake {
    bool isRound; // else each direction goes to and fro between limits that are left to chance
    Axis right, up;
    float time, elapsed = 0; // seconds; `time` below 0: for ever
    float frequency, strength, edgeStrength, radius;
    Vector position;
  };
  std::vector<Shake> m_shakes;
};

} // namespace vexxed
