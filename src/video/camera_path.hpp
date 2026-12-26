// A flight of the camera through given points, for videos. Only the calculation.
#pragma once

#include "video/flying_camera.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

class CameraPath {
public:
  // Each line is a moment in seconds, where the camera is (x y z) and where it looks at (x y z). # begins a comment.
  // Returns nothing, and a message in `error`, if a line is not valid or later than the next one.
  static std::optional<CameraPath> Parse(std::string_view text, std::string& error);

  // On a smooth curve through the points. Before the first and after the last one, the camera stands still.
  FlyingCamera At(float seconds) const;

private:
  struct Point {
    float seconds;
    std::array<float, 6> place; // the camera, then what it looks at
  };
  std::vector<Point> m_points;
};

} // namespace vexxed
