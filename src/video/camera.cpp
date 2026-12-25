#include "camera.hpp"

#include "picture.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vexxed {
namespace {

void Load(const Mtx44 projection, const Mtx view) {
  SetUpFlatDrawing(); // for the screen area
  GXSetProjection(projection, GX_PERSPECTIVE);
  GXLoadPosMtxImm(view, GX_PNMTX0);
  GXLoadNrmMtxImm(view, GX_PNMTX0);
}

} // namespace

void SetUpCamera(const std::array<float, 3>& low, const std::array<float, 3>& high, float degrees, Mtx view,
                 float farther) {
  float middle[3];
  float radius = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    middle[i] = (low[i] + high[i]) / 2;
    radius += (high[i] - middle[i]) * (high[i] - middle[i]);
  }
  radius = std::max(std::sqrt(radius), 0.001f);

  constexpr float kFieldOfView = 40;
  constexpr float kPi = 3.14159265f;
  constexpr float kTilt = 20 * kPi / 180; // looks a little from above
  const float distance = radius / std::sin(kFieldOfView / 2 * kPi / 180);
  Mtx44 projection;
  C_MTXPerspective(projection, kFieldOfView, kScreenWidth / kScreenHeight, std::max(distance - radius, radius * 0.01f),
                   distance + radius * farther);
  const float turn = degrees * kPi / 180;
  const float s = std::sin(turn), c = std::cos(turn);
  const float ts = std::sin(kTilt), tc = std::cos(kTilt);
  // Turn around the vertical axis, tilt, move away from the camera
  const Mtx turned = {{c, 0, s, 0}, {ts * s, tc, -ts * c, 0}, {-tc * s, ts, tc * c, -distance}};
  for (std::size_t row = 0; row < 3; ++row) {
    std::copy_n(turned[row], 4, view[row]);
    view[row][3] -= view[row][0] * middle[0] + view[row][1] * middle[1] + view[row][2] * middle[2];
  }

  Load(projection, view);
}

void SetUpStandingCamera(const std::array<float, 3>& eye, float degrees, Mtx view) {
  Mtx44 projection;
  C_MTXPerspective(projection, 60, kScreenWidth / kScreenHeight, 0.2f, 2000);
  const float turn = degrees * 3.14159265f / 180;
  const float s = std::sin(turn), c = std::cos(turn);
  // The camera looks along its own -z axis, so its right is towards smaller x when it looks towards larger z.
  const Mtx turned = {{-c, 0, s, 0}, {0, 1, 0, 0}, {-s, 0, -c, 0}};
  for (std::size_t row = 0; row < 3; ++row) {
    std::copy_n(turned[row], 4, view[row]);
    view[row][3] = -(view[row][0] * eye[0] + view[row][1] * eye[1] + view[row][2] * eye[2]);
  }
  Load(projection, view);
}

} // namespace vexxed
