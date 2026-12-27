#include "preview.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace vexxed::explorer {

void Orbit::Turn(float x, float y) {
  yaw = std::remainder(yaw + x, 2 * std::numbers::pi_v<float>);
  pitch = std::clamp(pitch + y, -1.57f, 1.57f);
}

void Orbit::Zoom(float steps) { zoom = std::clamp(zoom * std::pow(1.12f, steps), 0.1f, 20.f); }

Matrix Orbit::View(const Vector& center, float distance) const {
  const float c = std::cos(yaw), s = std::sin(yaw), tc = std::cos(pitch), ts = std::sin(pitch);
  Matrix view = {{{c, 0, s, 0}, {ts * s, tc, -ts * c, 0}, {-tc * s, ts, tc * c, -distance}}};
  const auto offset = Rotate(view, center);
  for (std::size_t axis = 0; axis < 3; ++axis)
    view[axis][3] -= offset[axis];
  return view;
}

Framing::Framing(const std::vector<Vector>& positions) {
  using namespace vector_math;
  Vector low{}, high{};
  if (!positions.empty())
    low = high = positions.front();
  for (const auto& point : positions)
    for (std::size_t axis = 0; axis < 3; ++axis) {
      low[axis] = std::min(low[axis], point[axis]);
      high[axis] = std::max(high[axis], point[axis]);
    }
  center = (low + high) * 0.5f;
  radius = std::max(0.001f, Length(high - center));
  const auto view = Orbit{}.View(center, Distance());
  for (const auto& point : positions) {
    const auto [x, y, z] = Transform(view, point);
    halfWidth = std::max(halfWidth, std::abs(x / z));
    halfHeight = std::max(halfHeight, std::abs(y / z));
  }
}

float Framing::FieldOfView(float aspect, float zoom) const {
  const float tangent = std::max({halfHeight, halfWidth / aspect, 0.001f}) / (0.86f * zoom);
  return 2 * std::atan(tangent) * 180 / std::numbers::pi_v<float>;
}

} // namespace vexxed::explorer
