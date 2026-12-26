#include "menu/level_name.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAILED, line %d: %s\n", __LINE__, #condition);              \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

static bool IsNear(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main() {
  CHECK(LevelName::TextNumber(0) == 0 && LevelName::TextNumber(1) == 25 && LevelName::TextNumber(10) == 34);
  const auto start = LevelName::At(0), old = LevelName::At(1), both = LevelName::At(2.25f), usual = LevelName::At(4), end = LevelName::At(5.25f);
  CHECK(start.size() == 1 && start[0].isAstaran && start[0].opacity == 1 && IsNear(start[0].height, 0.01f)); // it grows
  CHECK(old.size() == 1 && old[0].isAstaran && old[0].opacity == 1 && old[0].height == 1);
  CHECK(both.size() == 2 && both[0].isAstaran && IsNear(both[0].opacity, 0.75f) && !both[1].isAstaran && both[1].opacity == 1);
  CHECK(usual.size() == 1 && !usual[0].isAstaran && usual[0].opacity == 1 && usual[0].height == 1);
  CHECK(end.size() == 1 && IsNear(end[0].opacity, 0.75f) && IsNear(end[0].height, 0.505f));
  CHECK(LevelName::At(-1).empty() && LevelName::At(5.6f).empty());
  if (failures == 0)
    std::puts("All level name tests passed.");
  return failures == 0 ? 0 : 1;
}
