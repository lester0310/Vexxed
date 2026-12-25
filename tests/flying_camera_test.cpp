// Tests of the camera that flies through a level.
#include "video/flying_camera.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }
static bool Near(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return Near(a[0], b[0]) && Near(a[1], b[1]) && Near(a[2], b[2]);
}

int main() {
  // What the camera sees: right is +x, up is +y and in front is -z.
  FlyingCamera camera;
  camera.eye = {10, 20, 30};
  CHECK(Near(Transform(camera.View(), {10, 20, 35}), {0, 0, -5}));
  CHECK(Near(Transform(camera.View(), {9, 22, 30}), {1, 2, 0}));
  camera.degrees = 90;
  CHECK(Near(Transform(camera.View(), {15, 20, 30}), {0, 0, -5}));
  CHECK(Near(Transform(camera.View(), {10, 20, 31}), {1, 0, 0}));
  camera.degrees = 0;
  camera.tilt = 45;
  CHECK(Near(Transform(camera.View(), {10, 21, 31}), {0, 0, -std::sqrt(2.0f)}));

  // Taking over from another camera changes nothing in the picture.
  camera = {{1, -2, 3}, 200, -35, 7};
  const FlyingCamera same = FlyingCamera::FromView(camera.View(), 12);
  CHECK(Near(same.eye, camera.eye) && Near(same.degrees, -160) && Near(same.tilt, -35) && same.speed == 12);
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t i = 0; i < 4; ++i)
      CHECK(Near(same.View()[row][i], camera.View()[row][i]));
  }

  // Moving: forward is where the camera looks, up is always up, and right is to the right in the picture.
  const auto move = [](const CameraControls& controls, float seconds = 1, float tilt = 0) {
    FlyingCamera moved{{0, 0, 0}, 0, tilt, 10};
    moved.Move(controls, seconds);
    return moved;
  };
  CameraControls controls;
  CHECK(!controls.IsActive() && Near(move(controls).eye, {0, 0, 0}));
  controls.forward = 1;
  CHECK(controls.IsActive() && Near(move(controls).eye, {0, 0, 10}) && Near(move(controls, 0.5f).eye, {0, 0, 5}));
  CHECK(Near(move(controls, 1, 30).eye, {0, 5, 10 * std::cos(3.14159265f / 6)}));
  controls.fast = true;
  CHECK(Near(move(controls).eye, {0, 0, 40}));
  controls = {};
  controls.right = 0.5f; // a stick that is pushed half way
  CHECK(Near(move(controls).eye, {-5, 0, 0}));
  controls.right = controls.forward = 1;
  CHECK(Near(std::hypot(move(controls).eye[0], move(controls).eye[2]), 10));
  controls = {};
  controls.up = 1;
  CHECK(Near(move(controls, 1, 60).eye, {0, 10, 0}));

  // Looking around
  controls = {};
  controls.degreesRight = 90;
  CHECK(Near(Transform(move(controls).View(), {-5, 0, 0}), {0, 0, -5})); // what was to the right is now in front
  controls = {};
  controls.turnUp = 1;
  CHECK(move(controls, 0.1f).tilt > 5 && move(controls, 100).tilt == 89);
  controls.turnUp = -1;
  CHECK(move(controls, 100).tilt == -89);

  controls = {};
  controls.speedSteps = 1;
  CHECK(!controls.IsActive() && move(controls).speed == 12.5f);
  controls.speedSteps = -1000;
  CHECK(move(controls).speed == 0.5f);

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
