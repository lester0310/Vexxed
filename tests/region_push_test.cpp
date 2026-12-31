// Checks what wind and currents do at a place. Needs no game files.
#include "files/level.hpp"
#include "game/region_push.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;
using Effect = RegionSettings::Effect;

static int failures = 0;
#define CHECK(condition)                                                                                               \
  do {                                                                                                                 \
    if (!(condition)) {                                                                                                \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                              \
      ++failures;                                                                                                      \
    }                                                                                                                  \
  } while (false)

static bool Near(const Vector& a, const Vector& b, float most = 0.02f) {
  return std::fabs(a[0] - b[0]) <= most && std::fabs(a[1] - b[1]) <= most && std::fabs(a[2] - b[2]) <= most;
}

static Vector Movement(const RegionSettings& region, const Vector& at, const Matrix& place = kNoChange, const LevelPath* path = nullptr) {
  RegionPush push;
  AddPush(push, region, place, path, at);
  return push.movement;
}

// The drag of a region counts for what is in it, unless it is water: there swimming slows him.
static void TestDrag() {
  RegionSettings air, water;
  air.drag = water.drag = 2;
  water.density = 1;
  RegionPush inAir, inWater;
  AddPush(inAir, air, kNoChange, nullptr, {});
  AddPush(inAir, air, kNoChange, nullptr, {});
  AddPush(inWater, water, kNoChange, nullptr, {});
  CHECK(inAir.drag == 4 && inWater.drag == 0 && inAir.IsNothing());
}

static void TestEffects() {
  RegionSettings region;
  CHECK(!region.Pushes());
  region.linear.strength = {0, 3, 0};
  region.drag = 2;
  RegionPush push;
  for (const Effect effect : {Effect::Force, Effect::DragForce, Effect::Movement, Effect::Speed}) {
    region.linear.effect = effect;
    AddPush(push, region, kNoChange, nullptr, {});
  }
  CHECK(region.Pushes() && !push.IsNothing() && RegionPush{}.IsNothing());
  CHECK(Near(push.force, {0, 300, 0}) && Near(push.dragForce, {0, 600, 0}) && Near(push.movement, {0, 3, 0}));
  CHECK(push.speed && Near(*push.speed, {0, 3, 0}));
  AddPush(push, region, kNoChange, nullptr, {});
  CHECK(Near(*push.speed, {0, 3, 0})); // a speed takes the place of the one before, the others add up
}

static void TestFields() {
  const Matrix place = PlaceObject({10, 0, 0}, {0, 90, 0}, {4, 4, 4}); // its size makes nothing stronger
  RegionSettings linear;
  linear.linear.effect = Effect::Movement;
  linear.linear.strength = {0, 0, 2};
  CHECK(Near(Movement(linear, {10, 0, 0}, place), {0, 0, 2}));
  linear.linear.isRelative = true;
  const Vector turned = Movement(linear, {10, 0, 0}, place);
  CHECK(std::fabs(std::fabs(turned[0]) - 2) < 0.01f && std::fabs(turned[2]) < 0.01f);

  RegionSettings point;
  point.point = {Effect::Movement, 1, 0.5f};
  CHECK(Near(Movement(point, {4, 0, 0}), {-3, 0, 0})); // towards the middle, stronger farther away
  point.point = {Effect::Movement, -1, -0.5f};
  CHECK(Near(Movement(point, {1, 0, 0}), {0.5f, 0, 0}) && Near(Movement(point, {4, 0, 0}), {})); // never the other way
  CHECK(Near(Movement(point, {}), {}));

  RegionSettings axial;
  axial.axial.effect = Effect::Movement;
  axial.axial.strength = {0, 2, 0};
  CHECK(Near(Movement(axial, {3, 5, 0}), {-2, 0, 0}));

  RegionSettings planar;
  planar.planar.effect = Effect::Movement;
  planar.planar.strength = {0, 2, 0};
  CHECK(Near(Movement(planar, {3, 5, 0}), {0, -2, 0}) && Near(Movement(planar, {3, -5, 0}), {0, 2, 0}));

  RegionSettings circular;
  circular.circular.effect = Effect::Movement;
  circular.circular.strength = {0, 2, 0};
  CHECK(Near(Movement(circular, {3, 5, 0}), {0, 0, -2}) && Near(Movement(circular, {0, 5, 3}), {2, 0, 0}));
}

static void TestPath() {
  std::vector<LevelPath::Point> points(2);
  points[1].position = {10, 0, 0};
  points[1].duration = 5;
  const LevelPath path = LevelPath("", 1, LevelPath::Type::Once, true, false, points).WithLengthOne();
  RegionSettings region;
  region.path.effect = Effect::Movement;
  region.path.strength = 3;
  CHECK(Near(Movement(region, {5, 0, 2}), {})); // without a path it does nothing
  for (const float x : {-5.0f, 0.0f, 5.0f, 10.0f, 15.0f})
    CHECK(Near(Movement(region, {x, 0, 2}, kNoChange, &path), {3, 0, 0}));
  region.path.inward = 1;
  CHECK(Near(Movement(region, {5, 0, 2}, kNoChange, &path), {3, 0, -1}));
  CHECK(Near(Movement(region, {15, 0, 0}, kNoChange, &path), {3, 0, 0})); // it does not hold him up behind the end
  CHECK(Near(Movement(region, {5, -2, 0}, kNoChange, &path), {3, 1, 0}));
  region.path.isFlat = true;
  CHECK(Near(Movement(region, {5, -2, 0}, kNoChange, &path), {3, 0, 0}));
}

int main() {
  TestDrag();
  TestEffects();
  TestFields();
  TestPath();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures == 0 ? 0 : 1;
}
