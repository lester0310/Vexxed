// Tests of the camera's flight through given points.
#include "video/camera_path.hpp"

#include <cmath>
#include <cstdio>

using vexxed::CameraPath;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

int main() {
  std::string error;
  const auto path = CameraPath::Parse("# a flight\n1 0 0 0  0 0 10\n2 10 0 0  10 0 10\n\n3 20 0 0  30 10 0 # up\n", error);
  CHECK(path.has_value());
  if (path) {
    CHECK(Near(path->At(0).eye[0], 0) && Near(path->At(9).eye[0], 20)); // stands still
    CHECK(Near(path->At(2).eye[0], 10) && Near(path->At(1.5f).eye[0], 5)); // evenly spaced points: an even speed
    CHECK(Near(path->At(1).degrees, 0) && Near(path->At(1).tilt, 0));
    CHECK(Near(path->At(3).degrees, 90) && Near(path->At(3).tilt, 45));
    const float before = path->At(1.999f).eye[0], now = path->At(2).eye[0], after = path->At(2.001f).eye[0];
    CHECK(std::fabs((now - before) - (after - now)) < 0.0005f); // no jerk at a point
  }
  CHECK(CameraPath::Parse("1 0 0 0 0 0 1", error).has_value());
  for (const char* wrong : {"", "1 2 3", "1 0 0 0 0 0 x", "1 0 0 0 0 0 1 2", "2 0 0 0 0 0 1\n2 0 0 0 0 0 1"})
    CHECK(!CameraPath::Parse(wrong, error));
  std::printf(failures == 0 ? "All camera path tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
