// The size of Vexx's body, and directions as he sees them. Only for the files of the class Vexx.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace vexxed::vexx_body {

inline constexpr float kPi = 3.14159265f;
inline constexpr float kRadians = kPi / 180;
inline constexpr float kGravity = 9.8f;
inline constexpr float kWalkable = 0.70710678f; // height of the direction of a slope of 45 degrees
inline constexpr float kRadius = 0.3f;          // of the three balls that are his body
inline constexpr float kFeet = -0.32f, kMiddle = -0.02f, kHead = 0.26f;
inline constexpr float kStepHeight = 0.36f;      // how far he can step up or down
inline constexpr float kLatestPress = 0.3f;      // fPLAYER_BUTTON_PRESS_DECAY_TIME: how long a pressed button waits
// Where he is, from the middle of his hands, when he has just caught a ledge or a wall
inline constexpr Vector kCatchPlace = {0, -0.85f, 0.4f};
inline constexpr float kGrabHeight = 0.51f, kGrabRadius = 0.75f; // of the ball that feels walls and ledges
inline constexpr Vector kHangPlace = {0, -0.5f, 0.25f}; // of his body, from the middle of his hands at a ledge

inline float ModAngle(float angle) { return std::remainder(angle, 2 * kPi); }
inline Vector ForwardOf(float yaw) { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
inline Vector RightOf(float yaw) { return {std::cos(yaw), 0, -std::sin(yaw)}; }
inline float YawOf(const Vector& direction) { return std::atan2(-direction[0], -direction[2]); }
// Turns something that is made for somebody who looks towards smaller z.
inline Vector Turned(const Vector& v, float yaw) {
  const float s = std::sin(yaw), c = std::cos(yaw);
  return {c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]};
}
// The value of a curve; `part` goes from 0 at its beginning to 1 at its end.
inline float At(const std::vector<float>& curve, float part) {
  const float at = std::clamp(part, 0.0f, 1.0f) * static_cast<float>(curve.size() - 1);
  const std::size_t first = std::min(static_cast<std::size_t>(at), curve.size() - 2);
  return curve[first] + (curve[first + 1] - curve[first]) * (at - static_cast<float>(first));
}
inline bool IsWall(const Hit& hit) { return std::fabs(hit.surface[1]) < kWalkable; } // SurfaceIsWall

} // namespace vexxed::vexx_body
