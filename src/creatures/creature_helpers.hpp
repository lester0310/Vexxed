// Small calculations that the files of the class Creature share
#pragma once

#include "files/vector.hpp"

namespace vexxed::creature_helpers {

inline constexpr float kPi = 3.14159265f, kRadians = kPi / 180, kGravity = 9.8f;

inline Vector Flat(const Vector& v) { return {v[0], 0, v[2]}; }
inline float FlatDistance(const Vector& a, const Vector& b) { return vector_math::Length(Flat(vector_math::operator-(a, b))); }

} // namespace vexxed::creature_helpers
