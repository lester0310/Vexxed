// Tests of how strongly the picture turns to one colour.
#include "game/screen_flash.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

int main() {
  ScreenFlash flash{{}, 0.5f, 1, 2, 4};
  const auto at = [&](float seconds) { flash.elapsed = seconds; return flash.StrengthFrom({}); };
  CHECK(Near(at(0), 0) && Near(at(0.5f), 0.25f) && Near(at(1), 0.5f) && Near(at(2.9f), 0.5f) && Near(at(5), 0.25f) && Near(at(7), 0));
  CHECK(!ScreenFlash({{}, 1, 0, 0, 1}).IsOver() && Near(ScreenFlash({{}, 1, 0, 0, 1}).StrengthFrom({}), 1)); // full at once
  CHECK(Near(ScreenFlash({{}, 1, 0, 1, 0, 0, {}, 0.5f}).StrengthFrom({}), 1) && ScreenFlash({{}, 1, 0, 1, 0, 0, {}, 1}).IsOver());
  // Only near its place
  const ScreenFlash local{{}, 1, 0, 1, 0, 10, {5, 0, 0}};
  CHECK(Near(local.StrengthFrom({5, 0, 0}), 1) && Near(local.StrengthFrom({10, 0, 0}), 0.75f) && Near(local.StrengthFrom({50, 0, 0}), 0));

  ScreenFlashes flashes;
  flashes.Start({{}, 1, 0, 1, 0});
  flashes.Start({{}, 1, 0, 2, 0});
  flashes.Update(1);
  CHECK(flashes.Get().size() == 1);
  flashes.Update(1);
  CHECK(flashes.Get().empty());
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
