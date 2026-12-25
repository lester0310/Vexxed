// Calculating with points and directions of three numbers.
#pragma once

#include <array>
#include <cmath>

namespace vexxed {

using Vector = std::array<float, 3>;

// Found only by code that asks for them, because they work on a type of the standard library.
namespace vector_math {

inline Vector operator+(const Vector& a, const Vector& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vector operator-(const Vector& a, const Vector& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vector operator*(const Vector& v, float s) { return {v[0] * s, v[1] * s, v[2] * s}; }
inline float Dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector Cross(const Vector& a, const Vector& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline float Length(const Vector& v) { return std::sqrt(Dot(v, v)); }
// The same direction with length 1. Something of length 0 gets the other direction.
inline Vector Direction(const Vector& v, const Vector& other) {
  const float length = Length(v);
  return length > 0 ? v * (1 / length) : other;
}

} // namespace vector_math
} // namespace vexxed
