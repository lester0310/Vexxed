// Finds the sound between two samples.
#pragma once

namespace vexxed {

// The curve through b and c that also fits to the samples before and after them (Catmull-Rom)
inline float Between(float a, float b, float c, float d, float t) {
  return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

} // namespace vexxed
