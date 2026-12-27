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

  vexx.Kill(settings);
  CHECK(vexx.health == Vexx::kMostHealth && !vexx.IsDying());

  CHECK(!vexx.Harm(settings, {0, 5, 0}, 10, HarmKind::Fall, [] { return 0.5f; }));
  CHECK(!vexx.Harm(settings, {0, 5, 0}, 10, HarmKind::Crushed, [] { return 0.5f; }));
  CHECK(!vexx.Harm(settings, {0, 5, 0}, 10, HarmKind::Lava, [] { return 0.5f; }));
  CHECK(vexx.health == Vexx::kMostHealth && !vexx.IsDying());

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
  // 1 second at 12 u/s forward (-z) and up (+y), no gravity
  CHECK(std::fabs(vexx.position[2] - (start[2] - 12.0f)) < 0.2f);
  CHECK(std::fabs(vexx.position[1] - (start[1] + 12.0f)) < 0.2f);

  // Fast mode = 4x speed
  controls.flyFast = true;
  controls.flyUp = 0;
  const float beforeZ = vexx.position[2];
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 0);
  CHECK(std::fabs(vexx.position[2] - (beforeZ - 48.0f)) < 0.5f);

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
