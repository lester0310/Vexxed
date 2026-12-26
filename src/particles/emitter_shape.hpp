// Where on the shape of an emitter a particle appears.
// The rules follow ShapeLine, ShapeCircle and the other functions with such names in the files emit_shape_*.cpp of Vexx Decompiled.
#pragma once

#include "files/matrix.hpp"
#include "files/particles.hpp"

#include <algorithm>
#include <cstdint>
#include <random>

namespace vexxed {

// Random numbers for particles. Fast, and the same on every computer.
class Chance {
public:
  explicit Chance(std::uint32_t seed = 1) : m_engine(seed) {}
  // From 0 to just below 1. The numbers of the engine have 31 bits, and a float holds 24 of them.
  float Unit() { return static_cast<float>(m_engine() >> 7) * (1.0f / 16777216.0f); }
  float Between(float low, float high) { return low + (high - low) * Unit(); }
  float Around(float range) { return range == 0 ? 0 : Between(-range, range); }
  std::uint32_t Below(std::uint32_t count) { return count > 1 ? std::min(static_cast<std::uint32_t>(Unit() * static_cast<float>(count)), count - 1) : 0; }

private:
  std::minstd_rand m_engine;
};

// Moves in the direction of the three angles in radians: first around z, then x, then y.
Matrix Turned(const Vector& angles);
Matrix AroundX(float angle);
Matrix AroundY(float angle);
Matrix AroundZ(float angle);

// The place, and with alignToShape also the direction, of the particle with this number, counted from 0. The numbers matter
// only for a shape that is divided into points.
Matrix PlaceOnShape(const ParticleEmitter& emitter, std::uint32_t number, Chance& chance);

} // namespace vexxed
