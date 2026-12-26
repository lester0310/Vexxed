// Checks the shot of the ground blast: how far it goes, and what stops it. Needs no game files.
#include "player/ground_blast.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition)                                                                                               \
  do {                                                                                                                 \
    if (!(condition)) {                                                                                                \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                              \
      ++failures;                                                                                                      \
    }                                                                                                                  \
  } while (false)

// Where a shot from this height hits, or nothing. `steps`: after how many frames
static std::optional<Vector> Shoot(float height, const std::vector<GroundBlast::Target>& targets, int& steps) {
  GroundBlast blast;
  blast.Start({0, height, 0});
  const SolidWorld nothing;
  for (steps = 1; steps < 100; ++steps)
    if (const auto place = blast.Update(1.0f / 60, nothing, targets))
      return place;
  return std::nullopt;
}

int main() {
  int steps = 0;
  CHECK(!Shoot(5, {}, steps)); // it ends by itself
  const auto near = Shoot(5, {{{0, 0, 0}, 1}}, steps);
  CHECK(near && std::fabs((*near)[1] - 1) < 0.01f && steps == 8); // 4 at 30 a second
  CHECK(!Shoot(9, {{{0, 0, 0}, 1}}, steps)); // more than 7.5 away
  CHECK(!Shoot(5, {{{1.5f, 0, 0}, 1}}, steps)); // beside it
  CHECK(!Shoot(5, {{{0, 8, 0}, 1}}, steps)); // above it
  const auto first = Shoot(6, {{{0, 0, 0}, 1}, {{0, 3, 0}, 1}}, steps);
  CHECK(first && std::fabs((*first)[1] - 4) < 0.01f);
  GroundBlast never;
  CHECK(!never.Update(1, {}, {}));
  std::printf(failures == 0 ? "All ground blast checks passed.\n" : "%d ground blast checks failed.\n", failures);
  return failures == 0 ? 0 : 1;
}
