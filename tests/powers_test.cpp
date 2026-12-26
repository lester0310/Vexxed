// Checks what the powers let Vexx do, on made-up floors and in made-up water. Needs no game files.
#include "player/vexx.hpp"
#include "player/vexx_modes.hpp"
#include "player/vexx_settings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition)                                                                                               \
  do {                                                                                                                 \
    if (!(condition)) {                                                                                                \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                              \
      ++failures;                                                                                                      \
    }                                                                                                                  \
  } while (false)

static bool Near(float a, float b, float most = 0.05f) { return std::fabs(a - b) <= most; }
constexpr float kPi = 3.14159265f;
constexpr float kCamera = -kPi / 2; // it looks towards larger x
using Action = Vexx::Action;
using Power = Vexx::Power;

// A floor at height 0, and water up to `depth` if it is not 0
static SolidWorld Floor(float depth = 0) {
  CollisionMesh mesh;
  mesh.corners = {{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}};
  mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 0}, {{0, 2, 3}, {0, 1, 0}, 0}};
  mesh.faceLists = {0, 1};
  mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  SolidWorld world;
  world.Place(world.AddMesh(mesh), kNoChange);
  if (depth > 0) {
    Water water;
    water.place = {{{100, 0, 0, 0}, {0, depth, 0, depth / 2}, {0, 0, 100, 0}}};
    water.drag = 1;
    world.SetWater({water});
  }
  return world;
}

struct Try {
  SolidWorld world;
  VexxSettings settings;
  Vexx vexx;
  float highest = -1000;

  explicit Try(SolidWorld level, float height = 0) : world(std::move(level)) {
    vexx.position = {0, height + Vexx::kSole + 0.01f, 0};
    vexx.yaw = kCamera;
  }
  void Run(float seconds, VexxControls controls = {}) {
    for (int i = 0; i < static_cast<int>(std::lround(seconds / Vexx::kStep)); ++i) {
      vexx.Step(settings, world, controls, kCamera);
      controls.jump = controls.attack = false;
      highest = std::max(highest, vexx.position[1] - Vexx::kSole);
    }
  }
};

static void TestGetting() {
  Try t(Floor());
  t.settings.Get(Clip::GetStone).length = 2;
  t.Run(0.2f);
  t.vexx.ChangePower("idle"); // means nothing here
  t.vexx.ChangePower("lose_powerup");
  CHECK(t.vexx.action == Action::Idle && t.vexx.power == Power::None);
  t.vexx.ChangePower("get_stone_powerup");
  CHECK(t.vexx.action == Action::GetStone && ModeName(t.vexx.action) == "get_stone_powerup");
  t.Run(1.9f, {0, 1});
  CHECK(t.vexx.action == Action::GetStone && t.vexx.power == Power::None && Near(t.vexx.position[0], 0));
  t.Run(0.3f);
  CHECK(t.vexx.action == Action::Idle && t.vexx.power == Power::Stone);
  t.vexx.ChangePower("lose_powerup");
  CHECK(t.vexx.power == Power::None);
  // A link can end it earlier.
  t.vexx.ChangePower("get_swim_powerup");
  t.vexx.ChangePower("fall");
  CHECK(t.vexx.power == Power::Swim && t.vexx.action == Action::Fall);
}

static void TestStone() {
  Try t(Floor());
  t.vexx.power = Power::Stone;
  t.Run(0.2f);
  t.Run(1, {0, 1});
  CHECK(Near(t.vexx.HorizontalSpeed(), 6, 0.2f)); // he needs 2 seconds
  t.Run(1.2f, {0, 1});
  CHECK(Near(t.vexx.HorizontalSpeed(), 12) && t.vexx.CurrentClip(t.settings) == Clip::StoneRun);
  t.Run(0.5f);
  CHECK(t.vexx.HorizontalSpeed() == 0);
  // He jumps less high, and cannot do anything else in the air.
  t.highest = 0;
  t.Run(0.05f, {0, 0, true, true});
  CHECK(t.vexx.action == Action::Jump);
  t.Run(0.05f, {0, 0, false, true, true, true});
  CHECK(t.vexx.action == Action::Jump);
  t.Run(1, {0, 0, false, true});
  const float height = 11 * 11 / (2 * 9.8f * 2.85f * 1.6f);
  CHECK(Near(t.highest, height, 0.15f) && t.vexx.onGround);
  t.Run(0.1f, {0, 0, false, false, false, true}); // no slash
  CHECK(t.vexx.action == Action::Idle);
  // Creatures and fire do nothing to him, but a press does.
  const auto chance = [] { return 0.5f; };
  t.vexx.Hurt(t.settings, {1, 0, 0}, 1);
  CHECK(!t.vexx.Harm(t.settings, {1, 0, 0}, 1, HarmKind::Fire, chance) && t.vexx.health == Vexx::kMostHealth);
  CHECK(t.vexx.Harm(t.settings, {1, 0, 0}, 1, HarmKind::Squashed, chance) && t.vexx.health == Vexx::kMostHealth - 1);
}

static void TestStoneInWater() {
  Try t(Floor(10), 6);
  t.vexx.power = Power::Stone;
  t.Run(2);
  CHECK(t.vexx.onGround && t.vexx.action == Action::Idle && !t.vexx.AirLeft());
  t.Run(1, {0, 1});
  CHECK(t.vexx.position[0] > 2 && t.vexx.onGround);
  t.vexx.ChangePower("lose_powerup");
  t.Run(0.1f);
  CHECK(t.vexx.IsUnderWater());
}

int main() {
  TestGetting();
  TestStone();
  TestStoneInWater();
  if (failures == 0)
    std::puts("powers: all checks passed");
  return failures == 0 ? 0 : 1;
}
