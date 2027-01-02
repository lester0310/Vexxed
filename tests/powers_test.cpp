// Checks what the powers let Vexx do, on made-up floors and in made-up water. Needs no game files.
#include "player/look_around.hpp"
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

// A floor at height 0, and water up to `depth` and a wall at `wall` if they are not 0
static SolidWorld Floor(float depth = 0, float wall = 0) {
  CollisionMesh mesh;
  mesh.corners = {{-500, 0, -500}, {-500, 0, 500}, {500, 0, 500}, {500, 0, -500}};
  mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 0}, {{0, 2, 3}, {0, 1, 0}, 0}};
  mesh.faceLists = {0, 1};
  mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  if (wall > 0) { // at this x, towards him
    mesh.corners.insert(mesh.corners.end(), {{wall, -10, -500}, {wall, -10, 500}, {wall, 400, 500}, {wall, 400, -500}});
    mesh.faces.push_back({{4, 5, 6}, {-1, 0, 0}, 0});
    mesh.faces.push_back({{4, 6, 7}, {-1, 0, 0}, 0});
    mesh.faceLists = {0, 1, 2, 3};
    mesh.nodes[0] = {{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 4};
  }
  SolidWorld world;
  world.Place(world.AddMesh(mesh), kNoChange);
  if (depth > 0) {
    Water water;
    water.place = {{{900, 0, 0, 0}, {0, depth, 0, depth / 2}, {0, 0, 900, 0}}};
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
  // Nothing throws him out of the rock that closes around him.
  t.vexx.Hurt(t.settings, {1, 0, 0}, 1);
  t.vexx.Knock(t.settings, {1, 0, 0}, Vector{5, 5, 0});
  t.vexx.Throw({5, 5, 0});
  CHECK(!t.vexx.Harm(t.settings, {1, 0, 0}, 1, HarmKind::Fire, [] { return 0.5f; }) && t.vexx.health == Vexx::kMostHealth);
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

static void TestGliding() {
  Try t(Floor(), 60);
  t.vexx.power = Power::Glide;
  t.Run(0.1f);
  CHECK(t.vexx.action == Action::Glide);
  t.Run(8);
  CHECK(Near(t.vexx.HorizontalSpeed(), 8, 0.2f) && Near(t.vexx.velocity[1], -2.73f)); // one faster in each second
  // Down he gets fast, and with that speed he can go up again.
  t.Run(1, {0, 1});
  CHECK(t.vexx.action == Action::GlideDive && t.vexx.lean < -1);
  const float low = t.vexx.position[1];
  t.Run(1, {0, -1});
  CHECK(t.vexx.action == Action::GlideBrake && t.vexx.position[1] > low - 5 && t.vexx.velocity[1] > 0);
  t.Run(1);
  const float yaw = t.vexx.yaw;
  t.Run(0.9f, {1, 0});
  CHECK(Near(std::remainder(yaw - t.vexx.yaw, 2 * kPi), 90 * kPi / 180) && t.vexx.bank < -0.5f);
  t.Run(20, {1, 0.1f}); // in circles
  t.Run(1);
  CHECK(t.vexx.onGround && t.vexx.power == Power::None && t.vexx.action == Action::Idle && t.vexx.lean == 0 && t.vexx.bank == 0);
  // At a wall he loses them, and turns around.
  Try wall(Floor(0, 10), 60);
  wall.vexx.power = Power::Glide;
  wall.Run(6);
  CHECK(wall.vexx.power == Power::None && !wall.vexx.IsGliding() && std::fabs(std::remainder(wall.vexx.yaw - kCamera, 2 * kPi)) > 3);
  CHECK(wall.vexx.lean == 0 && wall.vexx.position[0] < 9.9f);
  // Close to the ground his wings do not help.
  Try low2(Floor(), 1.5f);
  low2.vexx.power = Power::Glide;
  low2.Run(0.1f);
  CHECK(low2.vexx.action == Action::Fall);
}

// The wings throw him up, and carry him away.
static void TestGettingWings() {
  Try t(Floor(), 0);
  t.Run(0.5f);
  t.vexx.ChangePower("get_glide_powerup");
  const float ground = t.vexx.position[1];
  t.Run(1);
  CHECK(t.vexx.action == Action::GetGlide && Near(t.vexx.position[1], ground, 0.05f));
  t.Run(1.8f);
  CHECK(t.vexx.action == Action::GetGlide && t.vexx.position[1] > ground + 6 && t.vexx.position[1] < ground + 8);
  t.Run(0.3f);
  CHECK(t.vexx.action == Action::Glide && t.vexx.power == Power::Glide && t.vexx.HorizontalSpeed() > 8);
}

static void TestSwimming() {
  const auto swim = [](Power power) {
    Try t(Floor(40), 20);
    t.vexx.power = power;
    t.Run(1);
    VexxControls ahead;
    ahead.swim = 1;
    t.Run(3, ahead);
    return t;
  };
  Try usual = swim(Power::None), fast = swim(Power::Swim);
  CHECK(fast.vexx.HorizontalSpeed() > usual.vexx.HorizontalSpeed() * 1.3f);
  CHECK(usual.vexx.AirLeft() && !fast.vexx.AirLeft());
  const int health = fast.vexx.health;
  fast.Run(70);
  CHECK(fast.vexx.health == health && fast.vexx.power == Power::Swim);
  // A link protects him from the cold water, until something crushes him.
  const auto harm = [&](HarmKind kind) { return fast.vexx.Harm(fast.settings, {}, 1, kind, [] { return 0.5f; }); };
  fast.vexx.Protect(true);
  CHECK(!harm(HarmKind::Frozen) && fast.vexx.health == health);
  CHECK(!harm(HarmKind::Fall) && !harm(HarmKind::Frozen) && fast.vexx.health == health); // nor do regions to fall into, and it goes on
  fast.vexx.Protect(false);
  CHECK(harm(HarmKind::Frozen) && fast.vexx.health == health - 1);
  // Straight up he shoots out of the water, dives back, and still has the power. Usually he stops at the surface.
  VexxControls up;
  up.swim = 1;
  up.forward = -1;
  bool leapt = false, dived = false;
  for (int i = 0; i < 60 * 12 && !dived; ++i) {
    fast.Run(Vexx::kStep, up);
    leapt = leapt || (fast.vexx.action == Action::BurstLeap && ModeName(fast.vexx.action) == "water_burst_leap");
    dived = leapt && fast.vexx.action == Action::Dive;
  }
  CHECK(leapt && dived && fast.highest > 48);
  fast.Run(3);
  CHECK(fast.vexx.IsUnderWater() && fast.vexx.power == Power::Swim);
  usual.Run(8, up);
  CHECK(usual.highest < 41);
  fast.vexx.ChangePower("lose_powerup");
  CHECK(fast.vexx.power == Power::None && fast.vexx.IsUnderWater() && fast.vexx.AirLeft());
  // Losing glide power sets TakeLostGlide so slow time stops.
  Try glide(Floor(), 10);
  glide.vexx.power = Power::Glide;
  glide.vexx.ChangePower("lose_powerup");
  CHECK(glide.vexx.TakeLostGlide() && !glide.vexx.TakeLostGlide());
  // CBasicPhysics::CorrectSpeed clamps velocity to the 40 m/s of CGameSettings.
  glide.vexx.velocity = {200, 0, 0};
  glide.Run(Vexx::kStep);
  CHECK(vector_math::Length(glide.vexx.velocity) <= 40.01f);
  // PutHeartInGate enters GateBlast and finishes after its clip length.
  Try gate(Floor());
  gate.Run(0.2f);
  gate.vexx.Pose("put_heart_in_gate");
  CHECK(gate.vexx.action == Action::GateBlast);
  // LookAround on water turns body directly and stops cleanly on End, respecting custom Limits.
  LookAround look;
  SolidWorld empty;
  look.Start(0, {0, 1, -2}, {0, 1, 0}, 0, true);
  const float yawAfter = look.Step(empty, {0, 0, 0}, 0, {1, 0, 0, 0}, {-45, 60, 90, 180});
  CHECK(std::fabs(yawAfter) > 0.04f && look.IsOn());
  look.End();
  look.Step(empty, {0, 0, 0}, yawAfter, {}, {-45, 60, 90, 180});
  CHECK(!look.IsOn());
}

int main() {
  TestSwimming();
  TestGliding();
  TestGettingWings();
  TestGetting();
  TestStone();
  TestStoneInWater();
  if (failures == 0)
    std::puts("powers: all checks passed");
  return failures == 0 ? 0 : 1;
}
