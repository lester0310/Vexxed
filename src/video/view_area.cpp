#include "view_area.hpp"

#include <cmath>
#include <cstddef>

namespace vexxed {

ViewArea::ViewArea(float stretchX, float moveX, float stretchY, float moveY, const Matrix& view) {
  // A point is in the picture if -w <= x * stretch + z * move <= w, and w is -z.
  const std::array<std::array<float, 3>, 4> sides = {{{stretchX, 0, moveX - 1}, {-stretchX, 0, -moveX - 1},
                                                      {0, stretchY, moveY - 1}, {0, -stretchY, -moveY - 1}}};
  for (std::size_t i = 0; i < sides.size(); ++i) {
    Side& side = m_sides[i];
    side.distance = 0;
    for (std::size_t column = 0; column < 3; ++column)
      side.inward[column] = sides[i][0] * view[0][column] + sides[i][1] * view[1][column] + sides[i][2] * view[2][column];
    for (std::size_t row = 0; row < 3; ++row)
      side.distance += sides[i][row] * view[row][3];
  }
}

void ViewArea::Limit(const std::array<float, 3>& inward, float distance, const Matrix& view) {
  Side& side = m_sides.back();
  side = {{}, distance};
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column)
      side.inward[column] += inward[row] * view[row][column];
    side.distance += inward[row] * view[row][3];
  }
}

bool ViewArea::CanSee(const std::array<float, 3>& low, const std::array<float, 3>& high) const {
  constexpr float kMargin = 0.01f; // for rounding; Vexx is about 1.5 high
  for (const Side& side : m_sides) {
    float farthest = side.distance; // of all corners, the one that is farthest inside
    for (std::size_t i = 0; i < 3; ++i)
      farthest += side.inward[i] * (low[i] + high[i]) / 2 + std::fabs(side.inward[i]) * (high[i] - low[i]) / 2;
    if (farthest < -kMargin)
      return false;
  }
  return true;
}

} // namespace vexxed
