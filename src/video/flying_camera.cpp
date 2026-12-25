#include "flying_camera.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vexxed {
namespace {

using Vector = std::array<float, 3>;

constexpr float kRadians = 3.14159265f / 180;
constexpr float kMostTilt = 89; // straight up or down, the camera would not know where its top is

struct Axes {
  Vector right, up, forward;
};

Axes FindAxes(float degrees, float tilt) {
  const float s = std::sin(degrees * kRadians), c = std::cos(degrees * kRadians);
  const float ts = std::sin(tilt * kRadians), tc = std::cos(tilt * kRadians);
  return {{-c, 0, s}, {-s * ts, tc, -c * ts}, {s * tc, ts, c * tc}};
}

} // namespace

FlyingCamera FlyingCamera::FromView(const Matrix& view, float speed) {
  FlyingCamera camera;
  camera.speed = speed;
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t row = 0; row < 3; ++row)
      camera.eye[i] -= view[row][i] * view[row][3];
  }
  // The camera looks along its own -z axis.
  camera.degrees = std::atan2(-view[2][0], -view[2][2]) / kRadians;
  camera.tilt = std::clamp(std::asin(std::clamp(-view[2][1], -1.0f, 1.0f)) / kRadians, -kMostTilt, kMostTilt);
  return camera;
}

void FlyingCamera::Move(const CameraControls& controls, float seconds) {
  constexpr float kTurnSpeed = 110; // degrees a second
  constexpr float kFast = 4;
  constexpr float kStep = 1.25f;
  // To the right is towards smaller degrees.
  degrees = std::fmod(degrees - controls.turnRight * kTurnSpeed * seconds - controls.degreesRight, 360.0f);
  tilt = std::clamp(tilt + controls.turnUp * kTurnSpeed * seconds + controls.degreesUp, -kMostTilt, kMostTilt);
  speed = std::clamp(speed * std::pow(kStep, controls.speedSteps), 0.5f, 500.0f);

  const Axes axes = FindAxes(degrees, tilt);
  Vector way;
  float square = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    way[i] = controls.forward * axes.forward[i] + controls.right * axes.right[i] + (i == 1 ? controls.up : 0);
    square += way[i] * way[i];
  }
  // Two directions at once are not faster than one.
  const float distance = speed * (controls.fast ? kFast : 1) * seconds / std::max(std::sqrt(square), 1.0f);
  for (std::size_t i = 0; i < 3; ++i)
    eye[i] += way[i] * distance;
}

Matrix FlyingCamera::View() const {
  const Axes axes = FindAxes(degrees, tilt);
  const Vector back = {-axes.forward[0], -axes.forward[1], -axes.forward[2]};
  Matrix view;
  const Vector* const rows[] = {&axes.right, &axes.up, &back};
  for (std::size_t row = 0; row < 3; ++row) {
    const Vector& axis = *rows[row];
    view[row] = {axis[0], axis[1], axis[2], -(axis[0] * eye[0] + axis[1] * eye[1] + axis[2] * eye[2])};
  }
  return view;
}

} // namespace vexxed
