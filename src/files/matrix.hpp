// A small matrix that turns, scales and moves points.
#pragma once

#include <array>
#include <cstddef>

namespace vexxed {

// 3 rows of 4 numbers; the last of each row is the move. The same layout as Mtx of the GameCube's SDK.
using Matrix = std::array<std::array<float, 4>, 3>;

inline constexpr Matrix kNoChange = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};

inline std::array<float, 3> Rotate(const Matrix& m, const std::array<float, 3>& v) {
  std::array<float, 3> out;
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
  return out;
}

inline std::array<float, 3> Transform(const Matrix& m, const std::array<float, 3>& v) {
  std::array<float, 3> out = Rotate(m, v);
  for (std::size_t i = 0; i < 3; ++i)
    out[i] += m[i][3];
  return out;
}

// First `b`, then `a`.
inline Matrix Multiply(const Matrix& a, const Matrix& b) {
  Matrix out;
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 4; ++column)
      out[row][column] = a[row][0] * b[0][column] + a[row][1] * b[1][column] + a[row][2] * b[2][column];
    out[row][3] += a[row][3];
  }
  return out;
}

} // namespace vexxed
