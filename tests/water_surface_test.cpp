// Tests of the waves on a surface of water.
#include "game/water_surface.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using vexxed::Model;
using vexxed::Vector;
using vexxed::WaterSurface;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

int main() {
  std::minstd_rand random;
  const auto everywhere = [](const Vector&) { return true; };
  CHECK(WaterSurface({32, 0.01f, 0.1f}, 10, 10, everywhere, random).Patches() == 9); // at least 3 on each side
  CHECK(WaterSurface({96, 0.01f, 0.1f}, 10, 20, everywhere, random).Patches() == 3 * 5);
  CHECK(WaterSurface({96, 0.01f, 0.1f}, 20, 10, everywhere, random).Patches() == 5 * 3);
  // Ground only below the last column: the patch in front of it is there, too.
  CHECK(WaterSurface({64, 0.01f, 0.1f}, 10, 10, [](const Vector& place) { return place[0] > 0.2f && place[0] < 0.5f; }, random).Patches() == 6);

  const WaterSurface water({64, 0.01f, 0.1f}, 10, 10, everywhere, random);
  Model model;
  water.Build(model);
  CHECK(model.strips.size() == 9 && model.vertices.size() == 1 && model.vertices[0].Count() == 9 * 17 * 17);
  CHECK(model.strips[0].commands.size() == 3 + 16 * 16 * 4 * 10);
  const auto at = [&](std::size_t patch, std::size_t row, std::size_t column) { return model.vertices[0].Position(patch * 289 + row * 17 + column); };
  const float before = at(0, 4, 4)[1];
  CHECK(Near(at(0, 0, 0)[0], -0.5f) && Near(at(8, 16, 16)[0], 0.5f) && Near(at(8, 16, 16)[2], 0.5f));
  for (const float seconds : {0.0f, 1.0f, 2.5f}) {
    water.Move(model, seconds);
    float low = 1, high = -1;
    for (std::size_t i = 0; i < 17; ++i) {
      CHECK(Near(at(0, i, 16)[1], at(1, i, 0)[1]) && Near(at(0, 16, i)[1], at(3, 0, i)[1])); // no gaps between the patches
      for (std::size_t j = 0; j < 17; ++j) {
        low = std::min(low, at(4, i, j)[1]);
        high = std::max(high, at(4, i, j)[1]);
      }
    }
    CHECK(low >= -0.1f && low < -0.05f && high <= 0.1f && high > 0.05f);
  }
  CHECK(!Near(before, at(0, 4, 4)[1]));
  water.Move(model, 256 / 60.0f); // one round
  CHECK(std::fabs(before - at(0, 4, 4)[1]) < 0.001f);
  if (failures == 0)
    std::puts("All checks passed.");
  return failures == 0 ? 0 : 1;
}
