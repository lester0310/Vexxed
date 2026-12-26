// Tests the waves in the picture under water.
#include "game/water_warp.hpp"
#include "link_builder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::printf("Line %d: this is wrong: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while (false)

using Parts = std::vector<TextPart>;

static void Tell(WaterWarp& warp, Parts parts) {
  const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Entered"), {Event("PostWW", std::move(parts))})}));
  warp.Handle(links.All()[0].events[0].parameters);
}

int main() {
  WaterWarp warp;
  CHECK(!warp.IsOn());
  Tell(warp, {Value("a", 1), Value("c", 0xFF8000), Value("rs", 100)}); // the lowest byte is red
  CHECK(warp.IsOn() && warp.Color()[0] == 0 && std::fabs(warp.Color()[1] - 0.5f) < 0.01f && warp.Color()[2] == 1);

  const auto before = warp.PartAt(1, 2);
  float farthest = 0;
  bool isInside = true;
  for (int frame = 0; frame < 6000; ++frame) {
    warp.Update(1 / 60.0f);
    for (std::size_t row = 0; row < WaterWarp::kSide; ++row)
      for (std::size_t column = 0; column < WaterWarp::kSide; ++column)
        for (const float part : warp.PartAt(row, column))
          isInside = isInside && part >= -1e-5f && part <= 1 + 1e-5f; // never beside the picture
    farthest = std::max(farthest, std::fabs(warp.PartAt(1, 2)[0] - before[0]));
  }
  CHECK(isInside && farthest > 0.005f && farthest <= 2 * WaterWarp::kFarthest);

  Tell(warp, {Value("a", 2)});
  CHECK(!warp.IsOn());
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
