// Tests of the shadows: how Vexx's light sees him, and the spots below others.
#include "game/level_lights.hpp"
#include "game/shadows.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.002f; }
static bool Near(const Vector& a, const Vector& b) { return Near(a[0], b[0]) && Near(a[1], b[1]) && Near(a[2], b[2]); }

// Where a point of the level is in the picture
static Vector InPicture(const ShadowView& view, const Vector& point) {
  const Vector at = Transform(view.ToPicture(), point);
  return {at[0] / at[2], at[1] / at[2], at[2]};
}

static void TestAim() {
  const Vector target{10, 5, -3};
  const ShadowView above = AimShadow({10, 7, -3}, target, 2); // too near: it moves to 48 m
  CHECK(Near(above.direction, {0, -1, 0}) && Near(above.lamp, {10, 6, -3}) && Near(above.stretch, 24));
  CHECK(Near(InPicture(above, target), {0.5f, 0.5f, 48}));
  CHECK(Near(Transform(above.toLight, target), {0, 0, -48}));
  for (const Vector side : {Vector{2, 0, 0}, Vector{0, 0, 2}, Vector{-2, 0, 0}}) { // the picture shows 2 m in each direction
    const Vector at = InPicture(above, {target[0] + side[0], target[1], target[2] + side[2]});
    CHECK(Near(std::fabs(at[0] - 0.5f) + std::fabs(at[1] - 0.5f), 0.5f));
  }
  const ShadowView low = AimShadow({110, 5, -3}, target, 2); // never more than 15 degrees from above
  CHECK(Near(low.direction, {-std::sin(0.2617994f), -std::cos(0.2617994f), 0}));
  const ShadowView fixed = AimShadow({110, 5, -3}, target, 2, true);
  CHECK(Near(fixed.direction, {-1, 0, 0}) && Near(InPicture(fixed, {5, 5, -3}), {0.5f, 0.5f, 105}));
  CHECK(Near(AimShadow({10, 5000, -3}, target, 2).stretch, 1 / 0.00873f)); // too far
  CHECK(Near(AimShadow(target, target, 2).direction, {0, -1, 0}));
}

static void TestSource() {
  LevelLights lights;
  CHECK(!lights.ShadowSource({}));
  LevelLight sun, point;
  sun.kind = LevelLight::Kind::Sun;
  sun.color = point.color = {1, 1, 1};
  sun.strength = 1;
  point.strength = 3;
  lights.Add(sun, {0, 50, 0}, 1, false);
  CHECK(Near(*lights.ShadowSource({1, 2, 3}), {0, 100, 0})); // all are off
  lights.Add(sun, {0, 60, 0}, 1);
  lights.Add(point, {1, 0, 0}, 20);
  CHECK(Near(*lights.ShadowSource({100, 0, 0}), {0, 60, 0})); // out of its reach
  const Vector mixed = *lights.ShadowSource({0, 0, 0});
  CHECK(Near(mixed[0], 0.75f) && std::fabs(mixed[1] - 15) < 0.01f);
  LevelLights far;
  sun.kind = LevelLight::Kind::Directional;
  far.Add(sun, {0, 1, 1}, 1);
  CHECK(Near(*far.ShadowSource({1, 2, 3}), {1, 102, 103}));
}

static void TestSpots() {
  SpotShadow spot;
  spot.Apply(Group("actor_variables", {Value("a_shl", 3)}));
  CHECK(spot.width == 3 && spot.height == 0 && !spot.IsEmpty());
  spot.Apply(Group("actor_variables", {Value("a_shw", 2), Value("a_shh", 4), Value("a_shs", 0.5)}));
  CHECK(spot.length == 3 && spot.width == 2 && spot.height == 4 && spot.strength == 0.5f);
  const Matrix flat = spot.Place({1, 2, 3}, {0, 1, 0}, 0.5f, {2, 1, 1});
  CHECK(Near(Transform(flat, {1, 0, 1}), {1 + 3, 2.02f, 3 + 2.25f}));
  const float slope = std::sqrt(0.5f);
  const Matrix steep = spot.Place({}, {slope, slope, 0}, 0, {1, 1, 1});
  CHECK(Near(Transform(steep, {0, 1, 0}), {slope, slope + 0.02f, 0}));
  const Matrix wall = spot.Place({}, {1, 0, 0}, 0, {1, 1, 1}); // never steeper than that
  CHECK(Near(Transform(wall, {0, 1, 0}), {slope, slope + 0.02f, 0}));
  CHECK(SpotShadow::Opacity(5) == 1 && Near(SpotShadow::Opacity(14), 0.5f) && SpotShadow::Opacity(20) == 0);
  spot.Apply(Group("actor_variables", {Value("a_shl", 0)}));
  CHECK(spot.IsEmpty());
}

int main() {
  TestAim();
  TestSource();
  TestSpots();
  if (failures == 0)
    std::printf("All shadow tests passed\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
