#include "shadows.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;

} // namespace

Matrix ShadowView::ToPicture() const {
  Matrix out;
  for (std::size_t i = 0; i < 4; ++i) {
    const float depth = -toLight[2][i];
    out[0][i] = (stretch * toLight[0][i] + depth) / 2;
    out[1][i] = (depth - stretch * toLight[1][i]) / 2;
    out[2][i] = depth;
  }
  return out;
}

// CShadowManager::SetupShadowCamera
ShadowView AimShadow(Vector light, const Vector& target, float size, bool isFixed) {
  constexpr float kNearest = 48;                     // of the light
  constexpr float kMostTilt = 0.26179939f;           // 15 degrees
  constexpr float kNarrowest = 0.00873f;             // half the angle of the picture
  size = std::max(size, 0.01f);
  Vector away = light - target;
  float distance = Length(away);
  if (distance < 0.01f)
    away = {0, distance = kNearest, 0};
  else if (distance < kNearest) {
    away = away * (kNearest / distance);
    distance = kNearest;
  }
  if (!isFixed && away[1] < distance * std::cos(kMostTilt)) {
    const float across = std::hypot(away[0], away[2]);
    away = across < 0.1f ? Vector{0, kNearest, 0} : Vector{away[0], across / std::tan(kMostTilt), away[2]};
    distance = Length(away);
  }
  distance = std::min(distance, size / kNarrowest);

  ShadowView view;
  const Vector back = away * (1 / Length(away));
  Vector right = Cross({0, 0, 1}, back);
  if (Length(right) < 0.1f)
    right = Cross({0, 1, 0}, back);
  right = right * (1 / Length(right));
  const Vector up = Cross(back, right);
  const Vector eye = target + back * distance;
  for (std::size_t i = 0; i < 3; ++i) {
    view.toLight[0][i] = right[i];
    view.toLight[1][i] = up[i];
    view.toLight[2][i] = back[i];
  }
  view.toLight[0][3] = -Dot(right, eye);
  view.toLight[1][3] = -Dot(up, eye);
  view.toLight[2][3] = -Dot(back, eye);
  view.stretch = distance / size;
  view.lamp = target + back;
  view.direction = back * -1.0f;
  return view;
}

float SpotShadow::Opacity(float distance) { return std::clamp((kFarthest - distance) / (kFarthest - kFades), 0.0f, 1.0f); }

void SpotShadow::Apply(const TextPart& settings) {
  for (const TextPart& part : settings.parts) {
    float* value = part.name == "a_shl" ? &length : part.name == "a_shw" ? &width : part.name == "a_shh" ? &height : part.name == "a_shs" ? &strength : nullptr;
    if (!value)
      continue;
    *value = static_cast<float>(part.Number());
    if (width <= 0)
      width = length;
  }
}

// CActor::RenderShadow
Matrix SpotShadow::Place(const Vector& ground, const Vector& normal, float fraction, const Vector& scale) const {
  constexpr float kAbove = 0.02f, kMostTilt = 0.7853982f;
  const float size = std::max(1 + fraction * (strength - 1), 0.0f);
  const float flat = std::hypot(normal[0], normal[2]);
  const float tilt = std::min(std::atan2(flat, normal[1]), kMostTilt), yaw = std::atan2(normal[0], normal[2]);
  const float st = std::sin(tilt), ct = std::cos(tilt), sy = std::sin(yaw), cy = std::cos(yaw);
  const float x = width * size * scale[0], z = length * size * scale[2];
  return {{{cy * x, sy * st, sy * ct * z, ground[0]}, {0, ct, -st * z, ground[1] + kAbove}, {-sy * x, cy * st, cy * ct * z, ground[2]}}};
}

} // namespace vexxed
