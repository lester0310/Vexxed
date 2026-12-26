// Finds out what the camera cannot see, so that it does not have to be drawn. Only the calculation, so that
// it can be tested without a window.
#pragma once

#include "files/matrix.hpp"

#include <array>

namespace vexxed {

// The part of the space between the four sides of the picture, seen from one model.
class ViewArea {
public:
  // The numbers of a perspective: how much it stretches the picture, and how far it moves its middle.
  // `view` leads from the model to the camera, which looks towards smaller z.
  ViewArea(float stretchX, float moveX, float stretchY, float moveY, const Matrix& view);

  // Nothing outside of this plane can be seen either. As the camera sees it: its direction inwards, and how far the camera is inside.
  void Limit(const std::array<float, 3>& inward, float distance, const Matrix& view);

  // No sides: everything can be seen.
  static ViewArea Everything() { return ViewArea(); }

  // Whether a part of the box between two corners could be seen. Sometimes true for a box that is just
  // outside of a corner of the picture, but never false for one that can be seen.
  bool CanSee(const std::array<float, 3>& low, const std::array<float, 3>& high) const;

private:
  ViewArea() = default;

  struct Side {
    std::array<float, 3> inward;
    float distance;
  };
  std::array<Side, 5> m_sides{}; // the last one is that of Limit
};

} // namespace vexxed
