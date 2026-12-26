// Tests when Vexx and the creatures flash after a hit.
#include "game/hit_flash.hpp"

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

static void TestVexx() {
  VexxFlash flash;
  CHECK(!flash.Update(1 / 60.0f, 0, 3));
  int early = 0, late = 0;
  for (int i = 0; i < 180; ++i) {
    const bool shows = flash.Update(1.001f / 60, 3 - static_cast<float>(i) / 60, 3);
    early += shows && i < 60 ? 1 : 0;
    late += shows && i >= 120 ? 1 : 0;
  }
  CHECK(early > 2 * late && late > 0);
  for (int i = 0; i < 40; ++i)
    flash.Update(1.001f / 60, 0, 3);
  CHECK(!flash.Update(1.001f / 60, 0, 3)); // never stays on
}

static void TestCreature() {
  CreatureFlash flash;
  CHECK(!flash.Update(1.001f / 60, 5));
  int shown = 0;
  for (int i = 0; i < 60; ++i)
    shown += flash.Update(1.001f / 60, 4) ? 1 : 0;
  CHECK(shown >= 5 && shown <= 7); // half of 12 pictures
  CHECK(!flash.Update(1.001f / 60, 6) && !flash.Update(1.001f / 60, 6)); // it came back
}

int main() {
  TestVexx();
  TestCreature();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
