// Tests of the calculation that finds what the camera cannot see.
#include "video/view_area.hpp"

#include <cmath>
#include <cstdio>
#include <random>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

int main() {
  // The picture is twice as wide as high: at a distance of 10 it shows x from -10 to 10 and y from -5 to 5.
  const ViewArea area(1, 0, 2, 0, kNoChange);
  CHECK(area.CanSee({-1, -1, -11}, {1, 1, -10}));
  CHECK(!area.CanSee({-1, -1, 10}, {1, 1, 11}));     // behind the camera
  CHECK(area.CanSee({-100, -100, -100}, {100, 100, 100})); // around the camera
  CHECK(area.CanSee({9, 0, -10}, {20, 1, -10}));     // one end is in the picture
  CHECK(!area.CanSee({11, 0, -10}, {20, 1, -10}));
  CHECK(!area.CanSee({-20, 0, -10}, {-11, 1, -10}));
  CHECK(!area.CanSee({0, 6, -10}, {1, 7, -10}));
  CHECK(!area.CanSee({0, -7, -10}, {1, -6, -10}));
  CHECK(area.CanSee({0, 0, -10}, {0, 0, -10}));      // a single point
  CHECK(!ViewArea(1, 0, 2, 0, {{{1, 0, 0, 50}, {0, 1, 0, 0}, {0, 0, 1, 0}}}).CanSee({-1, -1, -11}, {1, 1, -10}));

  CHECK(ViewArea::Everything().CanSee({-1, -1, 10}, {1, 1, 11}));

  // Never false for a box with a point that is in the picture
  std::mt19937 random(1);
  std::uniform_real_distribution<float> number(-1, 1);
  int seen = 0, hidden = 0;
  for (int i = 0; i < 20000; ++i) {
    Matrix view;
    for (auto& row : view)
      row = {number(random) * 2, number(random) * 2, number(random) * 2, number(random) * 30};
    std::array<float, 3> low, high, point;
    for (std::size_t axis = 0; axis < 3; ++axis) {
      low[axis] = number(random) * 30;
      high[axis] = low[axis] + (number(random) + 1) * 5;
      point[axis] = low[axis] + (high[axis] - low[axis]) * (number(random) + 1) / 2;
    }
    const auto p = Transform(view, point);
    constexpr float kStretchX = 1.3f, kMoveX = 0.1f, kStretchY = 1.7f, kMoveY = -0.2f;
    const bool inPicture = p[2] < 0 && std::fabs(p[0] * kStretchX + p[2] * kMoveX) <= -p[2] &&
                           std::fabs(p[1] * kStretchY + p[2] * kMoveY) <= -p[2];
    const bool canSee = ViewArea(kStretchX, kMoveX, kStretchY, kMoveY, view).CanSee(low, high);
    CHECK(canSee || !inPicture);
    seen += inPicture;
    hidden += !canSee;
  }
  CHECK(seen > 1000 && hidden > 1000); // both happened often enough to mean something

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
