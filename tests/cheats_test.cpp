// Tests for God Mode and Fly Mode cheats on Vexx.
#include "collision/solid_world.hpp"
#include "game/cheats.hpp"
#include "player/vexx.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestGodMode() {
  VexxSettings settings;
  Vexx vexx;
  vexx.position = {0, 5, 0};
  vexx.health = Vexx::kMostHealth;
  vexx.isInvincible = true;

  CHECK(!vexx.CanBeHurt());
  vexx.Hurt(settings, {1, 5, 0}, 3);
  CHECK(vexx.health == Vexx::kMostHealth && !vexx.IsDying());

  CHECK(!vexx.SeemsHurt()); // creatures do not know, and go on attacking
  for (const HarmKind kind : {HarmKind::Usual, HarmKind::Frozen, HarmKind::Drowned, HarmKind::Lava, HarmKind::Fire, HarmKind::Shock})
    CHECK(!vexx.Harm(settings, {0, 5, 0}, 10, kind, [] { return 0.5f; }));
  CHECK(vexx.health == Vexx::kMostHealth && !vexx.IsDying());
  // HandleDamage lets these through
  for (const HarmKind kind : {HarmKind::Squashed, HarmKind::Crushed, HarmKind::Quicksand, HarmKind::Fall, HarmKind::OtherFall}) {
    Vexx other;
    other.health = Vexx::kMostHealth;
    other.isInvincible = true;
    CHECK(other.Harm(settings, {0, 5, 0}, 10, kind, [] { return 0.5f; }) && other.health <= 0);
  }

  // Turning off restores normal damage
  vexx.isInvincible = false;
  CHECK(vexx.CanBeHurt());
  vexx.Hurt(settings, {1, 5, 0}, 2);
  CHECK(vexx.health == Vexx::kMostHealth - 2);
}

static void TestFlyMode() {
  VexxSettings settings;
  SolidWorld world;
  Vexx vexx;
  vexx.position = {0, 2, 0};
  vexx.SetFlying(true);
  CHECK(vexx.IsFlying() && !vexx.onGround);
  CHECK(!vexx.CanBeHurt());

  VexxControls controls;
  controls.forward = 1;
  controls.flyUp = 1;
  const Vector start = vexx.position;
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 0);
  // A second: 15 m forward (-z) and 10 up, no gravity
  CHECK(std::fabs(vexx.position[2] - (start[2] - 15.0f)) < 0.01f);
  CHECK(std::fabs(vexx.position[1] - (start[1] + 10.0f)) < 0.01f);

  // Fast mode = 4x speed
  controls.flyFast = true;
  controls.flyUp = 0;
  const float beforeZ = vexx.position[2];
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 0);
  CHECK(std::fabs(vexx.position[2] - (beforeZ - 60.0f)) < 0.1f);

  // Along the axes of the world: forward is +z, wherever the camera looks. A stick that is pushed a little does nothing.
  controls.flyFast = false;
  controls.flyByAxes = true;
  const float beforeAxes = vexx.position[2];
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 1);
  CHECK(std::fabs(vexx.position[2] - (beforeAxes + 15.0f)) < 0.1f && vexx.yaw == 0);
  controls.flyByAxes = false;
  controls.forward = 0.4f;
  vexx.Step(settings, world, controls, 0);
  CHECK(vexx.velocity[2] == 0);

  vexx.SetFlying(false);
  CHECK(!vexx.IsFlying() && vexx.action == Vexx::Action::Fall);
}

int main() {
  TestGodMode();
  TestFlyMode();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
