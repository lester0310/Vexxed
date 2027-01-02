// Checks how Vexx moves, on made-up floors, steps, walls and slopes. Needs no game files.
#include "animation/pose.hpp"
#include "files/level.hpp"
#include "player/play.hpp"
#include "player/vexx.hpp"
#include "player/vexx_modes.hpp"
#include "player/vexx_animator.hpp"
#include "player/vexx_settings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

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

static bool Near(float a, float b, float most = 0.02f) { return std::fabs(a - b) <= most; }
constexpr float kPi = 3.14159265f;
constexpr float kSole = Vexx::kSole;

// Builds a level from surfaces with four corners.
struct Builder {
  CollisionMesh mesh;
  // The front is where the corners go around against the clock.
  void Add(const Vector& a, const Vector& b, const Vector& c, const Vector& d, std::uint32_t kinds = 0) {
    const auto first = static_cast<std::uint32_t>(mesh.corners.size());
    mesh.corners.insert(mesh.corners.end(), {a, b, c, d});
    const Vector normal = Direction(Cross(b - a, c - a), {});
    const std::uint32_t flags = kinds << 16 | ((kinds & CollisionMesh::Face::kSlippery) != 0 ? 1 : 0); // the first material is ice
    mesh.faces.push_back({{first, first + 1, first + 2}, normal, flags});
    mesh.faces.push_back({{first, first + 2, first + 3}, normal, flags});
  }
  // Its top goes from height y0 at x0 to y1 at x1.
  void Floor(float x0, float x1, float z0, float z1, float y0, float y1, std::uint32_t kinds = 0) {
    Add({x0, y0, z0}, {x0, y0, z1}, {x1, y1, z1}, {x1, y1, z0}, kinds);
  }
  // `kinds`: those of its top; `below`: those of its bottom
  void Box(float x0, float x1, float z0, float z1, float y0, float y1, std::uint32_t kinds = 0, std::uint32_t sides = 0,
           std::uint32_t below = 0) {
    Floor(x0, x1, z0, z1, y1, y1, kinds);
    Add({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, below);
    Add({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, sides);
    Add({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, sides);
    Add({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, sides);
    Add({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, sides);
  }
  SolidWorld Build(float frictionOfIce = 0) {
    if (mesh.materials.empty()) {
      mesh.materials.resize(1);
      mesh.materials[0].friction = frictionOfIce;
    }
    CollisionMesh::Node node{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, static_cast<std::uint32_t>(mesh.faces.size())};
    for (std::uint32_t i = 0; i < mesh.faces.size(); ++i)
      mesh.faceLists.push_back(i);
    mesh.nodes = {node};
    SolidWorld world;
    world.Place(world.AddMesh(mesh), kNoChange);
    return world;
  }
};

// The camera looks towards larger x, so pushing forward goes there.
constexpr float kCamera = -kPi / 2;

struct Try {
  SolidWorld world;
  VexxSettings settings;
  Vexx vexx;
  float highest = -1000;

  Try(SolidWorld level, Vector feet) : world(std::move(level)) {
    vexx.position = feet + Vector{0, kSole + 0.01f, 0};
    vexx.yaw = kCamera;
    Run(0.1f, {});
  }
  void Run(float seconds, VexxControls controls, const std::function<void()>& each = {}) {
    const int steps = static_cast<int>(std::lround(seconds / Vexx::kStep));
    for (int i = 0; i < steps; ++i) {
      vexx.Step(settings, world, controls, kCamera);
      controls.jump = false;
      highest = std::max(highest, vexx.position[1] - kSole);
      if (each)
        each();
    }
  }
  float Feet() const { return vexx.position[1] - kSole; }
};

constexpr VexxControls kStand{}, kRun{0, 1, false, false};

static SolidWorld Flat() {
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  return level.Build();
}

// The plate under him vanishes while he stands still.
static void TestGroundVanishes() {
  Try t(Flat(), {0, 0, 0});
  t.Run(0.5f, kStand);
  CHECK(t.vexx.onGround);
  t.world.SetSolid(0, false);
  t.Run(0.5f, kStand);
  CHECK(!t.vexx.onGround && t.Feet() < -1);
}

// What comparing whole scenes with the original in Dolphin has shown (docs/notes/compare.md)
static void TestAsInOriginal() {
  using Action = Vexx::Action;
  const Try stands(Flat(), {0, 0, 0});
  {
    // He turns before he runs, however long he has stood, and finishes a turn when the stick is let go.
    Try t = stands;
    t.Run(1, kStand);
    t.Run(0.1f, {0, -1});
    CHECK(t.vexx.action == Action::Idle && Near(t.vexx.HorizontalSpeed(), 0));
    t.Run(0.5f, kStand);
    CHECK(t.vexx.action == Action::Idle && std::cos(t.vexx.yaw - kCamera) < -0.99f);
  }
  {
    // He gets slower in the first step of a skid already, and skids on in his direction, wherever he looks.
    Try t = stands;
    t.Run(1, kRun);
    const float speed = t.vexx.HorizontalSpeed();
    t.Run(Vexx::kStep, kStand);
    CHECK(t.vexx.action == Action::Skid && t.vexx.HorizontalSpeed() < speed - 0.01f);
    t.vexx.yaw += 0.5f;
    t.Run(0.1f, kStand);
    CHECK(t.vexx.action == Action::Skid && Near(t.vexx.position[2], 0));
  }
  {
    // An animation that plays once ends a picture early.
    Try t = stands;
    t.settings.Get(Clip::Slash1).length = 0.78f;
    int steps = 0;
    t.Run(Vexx::kStep, {0, 0, false, false, false, true, true});
    CHECK(t.vexx.action == Action::Slash1);
    for (; steps < 100 && t.vexx.action == Action::Slash1; ++steps)
      t.Run(Vexx::kStep, kStand);
    CHECK(steps == 45);
  }
  {
    // In a slash, links see and change only what is left of his run, not what the animation adds. One of them stops him when his
    // claws hit a wall; then the animation alone moves him.
    Try t = stands;
    t.settings.Get(Clip::Slash1).length = 0.78f;
    t.Run(1, kRun);
    t.Run(Vexx::kStep, {0, 1, false, false, false, true, true});
    t.Run(0.1f, kStand);
    CHECK(t.vexx.action == Action::Slash1 && Length(t.vexx.LinkSpeed()) > 2 && Length(t.vexx.LinkSpeed()) < t.vexx.HorizontalSpeed());
    Try stopped = t;
    stopped.vexx.SetLinkSpeed({});
    t.Run(0.3f, kStand);
    stopped.Run(0.3f, kStand);
    CHECK(Near(Length(stopped.vexx.LinkSpeed()), 0) && Length(t.vexx.LinkSpeed()) > 1);
    CHECK(stopped.vexx.action == Action::Slash1 && Length(stopped.vexx.position - t.vexx.position) > 0.5f);
  }
  {
    // A jump that he wants up to 0.3 seconds before he lands
    const auto jumps = [](int early) {
      Try t(Flat(), {0, 4, 0});
      int steps = 0;
      for (Try falls = t; !falls.vexx.onGround && steps < 200; ++steps)
        falls.Run(Vexx::kStep, kStand);
      t.Run(static_cast<float>(steps - early) * Vexx::kStep, kStand);
      t.Run(Vexx::kStep, {0, 0, true, true});
      bool landed = false, jumped = false;
      t.Run(0.6f, {0, 0, false, true}, [&] {
        landed = landed || t.vexx.onGround;
        jumped = jumped || (landed && !t.vexx.onGround);
      });
      return jumped;
    };
    CHECK(jumps(17) && !jumps(20));
  }
  {
    // Nothing is left of the speed of an uppercut when it ends in the air.
    Try t = stands;
    t.settings.Get(Clip::Uppercut).length = 0.667f;
    t.Run(0.2f, {0, 0, false, false, true});
    t.Run(Vexx::kStep, {0, 0, false, false, true, true, true});
    for (int i = 0; i < 100 && t.vexx.action == Action::Uppercut; ++i)
      t.Run(Vexx::kStep, kStand);
    CHECK(t.vexx.action == Action::Fall && t.vexx.velocity[1] < 0);
  }
  {
    // He never falls faster than 40 meters in a second.
    Try t(Flat(), {0, 200, 0});
    t.Run(3, kStand);
    const float before = t.Feet();
    t.Run(1, kStand);
    CHECK(!t.vexx.onGround && Near(before - t.Feet(), 40));
  }
}

// Links let him run through a door, and the stick does not steer him.
static void TestFakeRun() {
  Try t(Flat(), {0, 0, 0});
  t.vexx.FakeRun(true);
  t.vexx.velocity = {4, 0, 0};
  t.Run(1, {-1, -1, true, false});
  CHECK(t.vexx.action == Vexx::Action::FakeRun && t.vexx.onGround && Near(t.vexx.position[0], 4, 0.1f) && Near(t.vexx.position[2], 0));
  t.vexx.FakeRun(false);
  t.Run(0.2f, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle && Near(t.vexx.position[0], 4, 0.1f));
  t.vexx.FakeRun(true);
  t.Run(2.7f, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle); // nobody told him to stop
}

// Links let him push a door open, and hold the poses of the last scene until they say "idle".
static void TestPoses() {
  Try t(Flat(), {0, 0, 0});
  t.vexx.Pose("Open_Doors");
  t.Run(0.05f, kRun);
  CHECK(t.vexx.action == Vexx::Action::OpenDoors && Near(t.vexx.position[0], 0));
  t.Run(5, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle);
  t.vexx.Pose("powerup_finale");
  t.Run(8, kStand);
  CHECK(t.vexx.action == Vexx::Action::Finale);
  t.vexx.Pose("idle");
  CHECK(t.vexx.action == Vexx::Action::Idle);
  t.vexx.Pose("gate_blast_start");
  CHECK(t.vexx.action == Vexx::Action::GateBlast);
  t.vexx.Pose("idle");
  CHECK(t.vexx.action == Vexx::Action::Idle);
  t.vexx.Pose("cinema_crouch");
  t.Run(13, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle); // nobody told him to stop
  t.vexx.Pose("nudged_intentional");
  CHECK(t.vexx.action == Vexx::Action::Idle);
}

static void TestRunning() {
  Try t(Flat(), {0, 0, 0});
  CHECK(t.vexx.onGround && t.vexx.action == Vexx::Action::Idle && Near(t.Feet(), 0));
  t.Run(0.65f, kRun);
  CHECK(Near(t.vexx.velocity[0], 6, 0.2f)); // full speed after 0.65 seconds
  t.Run(1, kRun);
  CHECK(Near(t.vexx.velocity[0], 6) && Near(t.vexx.velocity[2], 0) && Near(t.vexx.averageSpeed, 6));
  CHECK(t.vexx.action == Vexx::Action::Move && Near(t.Feet(), 0));
  // Letting go: he skids, and stops after 0.3 seconds.
  const float start = t.vexx.position[0];
  t.Run(0.1f, kStand);
  CHECK(t.vexx.action == Vexx::Action::Skid);
  t.Run(0.4f, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle && t.vexx.HorizontalSpeed() < 0.05f);
  CHECK(Near(t.vexx.position[0] - start, 0.9f, 0.15f));
  // The stick a little: slower. Hardly: not at all.
  t.Run(1, {0, 0.725f, false, false});
  CHECK(Near(t.vexx.HorizontalSpeed(), 3, 0.05f));
  t.Run(1, {0, 0.25f, false, false});
  CHECK(t.vexx.HorizontalSpeed() < 0.05f);
  // To the right of the camera, which looks towards larger x, is larger z.
  t.Run(1, {1, 0, false, false});
  CHECK(Near(t.vexx.velocity[2], 6, 0.1f) && Near(t.vexx.velocity[0], 0));
  // Around: he stops first, turns, and runs back.
  t.Run(1.5f, {-1, 0, false, false});
  CHECK(Near(t.vexx.velocity[2], -6, 0.1f) && Near(t.Feet(), 0));
}

static void TestFriction() {
  Builder level;
  level.Floor(-200, 200, -200, 200, 0, 0);
  level.mesh.materials = {{0.2f, 0}};
  for (auto& face : level.mesh.faces)
    face.flags |= 1; // the first material
  Try t(level.Build(), {0, 0, 0});
  // Five times slower to run and to stop
  t.Run(0.65f, kRun);
  CHECK(Near(t.vexx.velocity[0], 6 * 0.2f, 0.1f));
  t.Run(4, kRun);
  CHECK(Near(t.vexx.velocity[0], 6));
  // Around a corner, he drifts on for a while.
  t.Run(0.3f, {0.7f, 0.7f, false, false});
  t.Run(0.3f, {1, 0, false, false});
  CHECK(t.vexx.velocity[0] > 0.5f && t.vexx.velocity[2] > 0.5f && Near(t.Feet(), 0));
  t.Run(4, {1, 0, false, false});
  CHECK(Near(t.vexx.velocity[0], 0, 0.3f) && Near(t.vexx.velocity[2], 6)); // the last bit fades slowly
  t.Run(0.5f, kStand);
  CHECK(t.vexx.HorizontalSpeed() > 3);
  t.Run(2, kStand);
  CHECK(t.vexx.HorizontalSpeed() < 0.05f);
}

static void TestJumping() {
  Try t(Flat(), {0, 0, 0});
  t.Run(0.3f, kStand);
  t.Run(0.2f, {0, 0, true, true});
  CHECK(t.vexx.action == Vexx::Action::Jump && !t.vexx.onGround);
  t.Run(0.6f, {0, 0, false, true});
  CHECK(Near(t.highest, 11 * 11 / (2 * 27.93f), 0.12f));
  // Right after landing, he jumps higher.
  while (!t.vexx.onGround)
    t.Run(Vexx::kStep, kStand);
  const float single = t.highest;
  t.Run(0.05f, kStand);
  t.Run(0.05f, {0, 0, true, true});
  CHECK(t.vexx.action == Vexx::Action::DoubleJump);
  t.Run(1.2f, {0, 0, false, true});
  CHECK(t.highest > single + 0.7f && t.vexx.onGround && Near(t.Feet(), 0));
  // Not if he waits, and the jump is lower if the button is let go.
  t.Run(0.5f, kStand);
  t.highest = 0;
  t.Run(1, {0, 0, true, false});
  CHECK(t.highest > 0.4f && t.highest < 1.2f);
  // A button that is pressed a moment too early counts.
  t.Run(0.5f, kStand);
  t.Run(Vexx::kStep, {0, 0, true, true});
  while (t.Feet() > 0.3f || t.vexx.velocity[1] > 0)
    t.Run(Vexx::kStep, {0, 0, false, true});
  t.Run(Vexx::kStep, {0, 0, true, true});
  CHECK(!t.vexx.onGround);
  t.Run(0.1f, {0, 0, false, true});
  CHECK(!t.vexx.onGround && t.vexx.velocity[1] > 5);
  // In the air he can change his direction, but not above his running speed.
  t.Run(2, kStand);
  t.Run(0.05f, {0, 1, true, true});
  t.Run(0.5f, {0, 1, false, true});
  CHECK(!t.vexx.onGround && t.vexx.velocity[0] > 5 && t.vexx.velocity[0] <= 6.001f);
}

// After 10 to 15 seconds he moves a little, and then stands as usual again.
static void TestTwitches() {
  using Action = Vexx::Action;
  Try t(Flat(), {0, 0, 0});
  for (std::size_t i = static_cast<std::size_t>(Clip::LookAround); i < kClips; ++i)
    t.settings.clips[i].length = 1;
  t.settings.worldTwitchChance = 100;
  t.vexx.SetWorld(3);
  const auto clip = [&] { return t.vexx.CurrentClip(t.settings); };
  t.Run(9.5f, kStand);
  CHECK(clip() == Clip::Idle);
  for (int i = 0; i < 60 && clip() == Clip::Idle; ++i)
    t.Run(0.1f, kStand);
  CHECK(clip() == Clip::Scout && t.vexx.action == Action::Idle);
  t.Run(1.1f, kStand);
  CHECK(clip() == Clip::Idle);
  for (int i = 0; i < 160 && clip() == Clip::Idle; ++i)
    t.Run(0.1f, kStand);
  CHECK(clip() == Clip::Scout);
  t.Run(0.1f, kRun); // it ends at once if he walks
  CHECK(clip() != Clip::Scout);
  t.Run(2, kStand);
  t.vexx.LetTwitch(false);
  bool hasMoved = false;
  for (int i = 0; i < 200; ++i) {
    t.Run(0.1f, kStand);
    hasMoved = hasMoved || clip() != Clip::Idle;
  }
  CHECK(!hasMoved);
}

static void TestCrouching() {
  using Action = Vexx::Action;
  constexpr VexxControls kCrouch{0, 0, false, false, true}, kCrouchRun{0, 1, false, false, true};
  constexpr float kGravity = 2.85f * 9.8f;
  Try t(Flat(), {0, 0, 0});
  // He stays where he is, whatever the stick does, until the button is let go.
  t.Run(0.5f, kCrouch);
  CHECK(t.vexx.action == Action::Crouch && t.vexx.CurrentClip(t.settings) == Clip::Crouch);
  t.Run(0.5f, kCrouchRun);
  CHECK(t.vexx.action == Action::Crouch && Near(t.vexx.position[0], 0));
  t.Run(0.05f, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle);
  // The high jump does not depend on how long the button is held.
  t.Run(0.1f, kCrouch);
  t.Run(1, {0, 0, true, false, true});
  CHECK(Near(t.highest, 15.5f * 15.5f / (2 * kGravity), 0.15f) && Near(t.vexx.position[0], 0));
  t.Run(1, kStand);
  CHECK(t.vexx.onGround && t.vexx.action == Action::Idle);

  // While running: he skids, and then stays crouched.
  t.Run(1, kRun);
  t.Run(0.1f, kCrouch);
  CHECK(t.vexx.action == Action::CrouchedSkid && t.vexx.CurrentClip(t.settings) == Clip::CrouchedSkid);
  t.Run(1, kCrouch);
  CHECK(t.vexx.action == Action::Crouch && t.vexx.HorizontalSpeed() < 0.05f);

  // The long jump: farther and lower
  t.Run(1, kRun);
  t.Run(Vexx::kStep, kCrouchRun);
  t.highest = 0;
  const float start = t.vexx.position[0];
  t.Run(Vexx::kStep, {0, 1, true, true, true});
  CHECK(t.vexx.action == Action::LongJump && Near(t.vexx.velocity[0], 11));
  while (!t.vexx.onGround)
    t.Run(Vexx::kStep, kCrouchRun);
  CHECK(Near(t.highest, 10 * 10 / (2 * kGravity), 0.1f));
  CHECK(Near(t.vexx.position[0] - start, 11 * 2 * 10 / kGravity, 0.5f));
  // Not twice in a row: the next jump goes up.
  CHECK(t.vexx.action == Action::CrouchedSkid);
  t.Run(Vexx::kStep, {0, 1, true, true, true});
  CHECK(t.vexx.action == Action::HighJump);

  // Jumping a moment before crouching is the same.
  Try early(Flat(), {0, 0, 0});
  early.Run(1, kRun);
  early.Run(0.05f, {0, 1, true, true, false});
  CHECK(early.vexx.action == Action::Jump);
  early.Run(Vexx::kStep, {0, 1, false, true, true});
  CHECK(early.vexx.action == Action::LongJump);
  // In the air, he can hardly steer it, and letting go does not stop it.
  early.Run(0.25f, kStand);
  CHECK(early.vexx.action == Action::LongJump && Near(early.vexx.velocity[0], 11));

  // Skidding under something low: he is pushed out again, and does not stand up in it.
  Builder low;
  low.Floor(-50, 50, -50, 50, 0, 0);
  low.Box(6, 20, -5, 5, 1.05f, 3);
  Try s(low.Build(), {0, 0, 0});
  while (s.vexx.position[0] < 5.3f)
    s.Run(Vexx::kStep, kRun);
  float farthest = 0;
  s.Run(2, kCrouch, [&] { farthest = std::max(farthest, s.vexx.position[0]); });
  CHECK(farthest > 5.75f && s.vexx.position[0] < farthest && s.vexx.action == Action::Crouch && Near(s.Feet(), 0));
  s.Run(0.5f, kStand);
  CHECK(s.vexx.action == Action::Idle && Near(s.Feet(), 0));

  // Just after running off an edge, he can still jump, but not later.
  Builder edge;
  edge.Floor(-50, 0, -50, 50, 0, 0);
  for (const float wait : {0.05f, 0.2f}) {
    Try e(edge.Build(), {-3, 0, 0});
    while (e.vexx.onGround)
      e.Run(Vexx::kStep, kRun);
    e.Run(wait, kRun);
    e.Run(Vexx::kStep, {0, 1, true, true, false});
    CHECK((e.vexx.action == Action::Jump) == (wait < 0.1f));
  }
}

// Something moves against him. Only where he has no room can it crush him.
static void TestShove() {
  Builder level;
  level.Floor(-50, 50, -50, 50, 0, 0);
  level.Box(3, 5, -5, 5, 0, 0.3f);
  level.Box(5, 7, -5, 5, 0, 3);
  Try t(level.Build(), {0, 0, 0});
  t.Run(0.1f, kStand);
  CHECK(!t.vexx.Shove(t.world, {0.5f, 0, 0}) && Near(t.vexx.position[0], 0.5f) && Near(t.Feet(), 0));
  CHECK(!t.vexx.Shove(t.world, {0, 0.5f, 0}) && Near(t.Feet(), 0.5f));
  t.Run(1, kStand);
  CHECK(t.vexx.onGround && t.vexx.Shove(t.world, {0, -0.2f, 0}) && Near(t.Feet(), 0)); // against the ground
  CHECK(!t.vexx.Shove(t.world, {0, -0.02f, 0}) && t.vexx.Shove(t.world, {0, -0.02f, 0})); // slowly: only both together are enough
  for (int i = 0; i < 30; ++i)
    CHECK(!t.vexx.Shove(t.world, {0.1f, 0, 0}));
  CHECK(Near(t.vexx.position[0], 3.5f, 0.05f) && Near(t.Feet(), 0.3f)); // up the step
  bool isStuck = false;
  for (int i = 0; i < 20; ++i)
    isStuck = t.vexx.Shove(t.world, {0.1f, 0, 0}) || isStuck;
  CHECK(isStuck && Near(t.vexx.position[0], 4.7f)); // the wall
}

static void TestObstacles() {
  // A step that he can go up, and a wall that is too high
  Builder level;
  level.Floor(-50, 50, -50, 50, 0, 0);
  level.Box(3, 5, -5, 5, 0, 0.3f);
  level.Box(5, 7, -5, 5, 0, 0.6f);
  level.Box(12, 14, -20, 20, 0, 3);
  {
    Try t(level.Build(), {0, 0, 0});
    bool wentUp = false;
    t.Run(4, kRun, [&] { wentUp = wentUp || (Near(t.Feet(), 0.6f) && t.vexx.onGround); });
    CHECK(wentUp && t.highest < 0.7f);
    CHECK(Near(t.vexx.position[0], 12 - 0.3f) && Near(t.Feet(), 0)); // down again, and stopped by the wall
    // Along the wall, and over it neither by running nor by jumping
    const float z = t.vexx.position[2];
    t.Run(1, {0.98f, 0.17f, false, false}); // more than 75 degrees from straight ahead, so his back leaves the wall
    CHECK(t.vexx.position[2] > z + 2 && Near(t.vexx.position[0], 12 - 0.3f));
    t.Run(1, {0, 1, true, true});
    CHECK(t.vexx.position[0] < 12 && Near(t.Feet(), 0));
  }
  { // At an angle he never turns his back to the wall, but runs on along it.
    Try t(level.Build(), {9, 0, -10});
    bool sneaked = false;
    t.Run(2, {0.7f, 0.7f, false, false}, [&] { sneaked = sneaked || t.vexx.action == Vexx::Action::WallSneak; });
    CHECK(!sneaked && t.vexx.position[2] > -5 && Near(t.vexx.position[0], 12 - 0.3f));
  }
  // Slowly up the same step
  {
    Try t(level.Build(), {2, 0, 0});
    t.Run(1.2f, {0, 0.725f, false, false});
    CHECK(Near(t.Feet(), 0.3f) || Near(t.Feet(), 0.6f));
  }
  // A ceiling
  Builder low;
  low.Floor(-50, 50, -50, 50, 0, 0);
  low.Box(-5, 5, -5, 5, 1.6f, 3);
  Try t(low.Build(), {0, 0, 0});
  t.Run(1, {0, 0, true, true});
  CHECK(t.highest < 0.5f && t.vexx.onGround);
}

static void TestWalls() {
  using Action = Vexx::Action;
  constexpr VexxControls kJump{0, 1, true, true}, kHold{0, 1, false, true};
  // Runs to a wall at x = 0 whose ground is at -5, and jumps there. `angle`: from which side, in degrees
  const auto approach = [&](std::uint32_t kinds, float angle, float distance, float wallHeight = 30) {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Add({0, 0, -100}, {0, 0, 100}, {0, wallHeight, 100}, {0, wallHeight, -100}, kinds);
    const float a = angle * kPi / 180;
    Try t(level.Build(), {-10 * std::cos(a), 0, -10 * std::sin(a)});
    VexxControls run{std::sin(a), std::cos(a), false, false};
    while (t.vexx.position[0] < -distance)
      t.Run(Vexx::kStep, run);
    run.jump = run.jumpHeld = true;
    t.Run(Vexx::kStep, run);
    run.jump = false;
    for (int i = 0; i < 60 && t.vexx.action != Action::WallGrab && !t.vexx.onGround; ++i)
      t.Run(Vexx::kStep, run);
    return t;
  };

  // Straight to the wall: he holds on for a quarter of a second, does not sink, and falls.
  Try t = approach(0, 0, 2.5f);
  CHECK(t.vexx.action == Action::WallGrab && t.vexx.CurrentClip(t.settings) == Clip::WallGrab && Length(t.vexx.velocity) == 0);
  CHECK(t.vexx.position[0] < -0.3f && t.vexx.position[0] > -0.8f && Near(t.vexx.lean, 0));
  Try falls = t;
  const float height = t.Feet();
  falls.Run(0.2f, kStand);
  CHECK(falls.vexx.action == Action::WallGrab && falls.Feet() == height);
  falls.Run(0.1f, kStand);
  CHECK(falls.vexx.action == Action::Fall);
  falls.Run(0.05f, kJump); // too late, not like after running off an edge
  CHECK(falls.vexx.action == Action::Fall);
  falls.Run(1.5f, kStand);
  CHECK(falls.vexx.onGround && Near(falls.Feet(), 0));

  // The jump goes straight away from it, although he pushes the stick to the wall. Letting the button go changes nothing.
  for (const VexxControls& after : {kHold, kStand}) {
    Try jump = t;
    jump.Run(Vexx::kStep, kJump);
    CHECK(jump.vexx.action == Action::WallJump && Near(jump.vexx.velocity[0], -6) && Near(jump.vexx.velocity[2], 0));
    CHECK(Near(jump.vexx.velocity[1], 12, 0.5f));
    jump.highest = 0;
    jump.Run(0.6f, after);
    CHECK(jump.vexx.action == Action::WallJumpFall && Near(jump.highest - height, 12 * 12 / (2 * 27.93f), 0.15f));
    jump.Run(1.5f, kStand);
    CHECK(jump.vexx.onGround && jump.vexx.position[0] < -4);
  }
  // On the way up he turns 30 degrees in a second, and keeps his speed.
  Try turns = t;
  turns.Run(Vexx::kStep, {1, 0, true, true});
  const float yaw = turns.vexx.yaw;
  turns.Run(0.3f, {1, 0, false, true});
  CHECK(Near(std::fabs(std::remainder(turns.vexx.yaw - yaw, 2 * kPi)), 9 * kPi / 180) && Near(turns.vexx.HorizontalSpeed(), 6));
  CHECK(turns.vexx.velocity[2] > 0.8f);

  // From 40 degrees, he leaves with 20 to the other side.
  Try side = approach(0, 40, 2);
  CHECK(side.vexx.action == Action::WallGrab);
  side.Run(Vexx::kStep, kJump);
  CHECK(Near(std::atan2(side.vexx.velocity[2], -side.vexx.velocity[0]), 20 * kPi / 180));
  CHECK(approach(0, 55, 1.5f).vexx.action == Action::WallGrab);
  CHECK(approach(0, 65, 1).vexx.action != Action::WallGrab);

  // Marked walls, one that is too low, and one that he reaches while he still rises quickly
  CHECK(approach(CollisionMesh::Face::kNoWallGrab, 0, 2.5f).vexx.action != Action::WallGrab);
  CHECK(approach(CollisionMesh::Face::kClimbable, 0, 2.5f).vexx.action != Action::WallGrab);
  CHECK(approach(0, 0, 2.5f, 1.5f).vexx.action != Action::WallGrab);
  CHECK(approach(0, 0, 1).vexx.action != Action::WallGrab);

  // Not from a high jump on its way up, and not long after he began to fall
  const auto fly = [&](Action action, float upSpeed, float distance) {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(0, 5, -50, 50, 0, 50);
    Try f(level.Build(), {-distance, 20, 0});
    f.vexx.action = action;
    f.vexx.onGround = false;
    f.vexx.velocity = {6, upSpeed, 0};
    bool grabs = false;
    f.Run(0.5f, kHold, [&] { grabs = grabs || f.vexx.action == Action::WallGrab; });
    return grabs;
  };
  CHECK(fly(Action::Jump, 8, 1.9f));
  CHECK(fly(Action::LongJump, 8, 1.9f));
  CHECK(!fly(Action::HighJump, 8, 1.9f));
  CHECK(!fly(Action::Jump, 2, 3)); // falls for about 0.3 s before he is there

  // Up between two walls. The button is pressed a little too early.
  Builder shaft;
  shaft.Floor(-100, 100, -100, 100, 0, 0);
  shaft.Box(0, 5, -50, 50, 0, 50);
  shaft.Box(-9, -3.4f, -50, 50, 3, 50);
  Try climb(shaft.Build(), {-2.4f, 0, 0});
  int jumps = 0;
  bool wasJump = false, toWall = true;
  climb.vexx.position = {-2.6f, 5, 0};
  climb.vexx.action = Action::Jump;
  climb.vexx.onGround = false;
  climb.vexx.velocity = {6, 7, 0};
  climb.vexx.yaw = kCamera;
  for (int i = 0; i < 240; ++i) {
    // Pressed in the air when he is slow enough to grab, and towards the wall ahead
    const bool press = i % 8 == 0 && climb.vexx.velocity[1] < 6;
    climb.Run(Vexx::kStep, {0, toWall ? 1.0f : -1.0f, press, true});
    const bool isJump = climb.vexx.action == Action::WallJump;
    if (isJump && !wasJump) {
      ++jumps;
      toWall = !toWall;
    }
    wasJump = isJump;
  }
  CHECK(jumps >= 4 && climb.highest > 12);

  // A wall that leans back: he leans with it.
  Builder leaning;
  leaning.Floor(-100, 0, -50, 50, 0, 0);
  leaning.Floor(0, 10, -50, 50, 0, 10 * std::tan(75 * kPi / 180));
  Try l(leaning.Build(), {-10, 0, 0});
  while (l.vexx.position[0] < -2.2f)
    l.Run(Vexx::kStep, kRun);
  l.Run(Vexx::kStep, kJump);
  for (int i = 0; i < 60 && l.vexx.action != Action::WallGrab; ++i)
    l.Run(Vexx::kStep, kHold);
  CHECK(l.vexx.action == Action::WallGrab && Near(l.vexx.lean, -15 * kPi / 180));
  l.Run(1, kStand);
  CHECK(l.vexx.lean == 0);
}

static void TestLedges() {
  using Action = Vexx::Action;
  constexpr auto kLedge = CollisionMesh::Face::kLedge;
  // Falls beside a box whose top is at height 5, and whose left side is at x = 0
  const auto fall = [&](std::uint32_t kinds, float ground = 0, float upSpeed = 0, float distance = 0.6f, float ceiling = 0) {
    Builder level;
    level.Floor(-100, 100, -100, 100, ground, ground);
    level.Box(0, 10, -3, 3, ground, 5, kinds);
    if (ceiling > 0)
      level.Box(-5, 10, -3, 3, ceiling, ceiling + 1);
    Try t(level.Build(), {-distance, 5, 0});
    for (const Clip clip : {Clip::ShimmyLeft, Clip::ShimmyRight})
      t.settings.Get(clip).length = 0.8f, t.settings.Get(clip).speed = 1.25f;
    t.settings.Get(Clip::PullUp).length = 1;
    t.vexx = {};
    t.vexx.position = {-distance, 5.6f, 0};
    t.vexx.velocity = {0, upSpeed, 0};
    t.vexx.yaw = kCamera;
    for (int i = 0; i < 60 && t.vexx.action != Action::LedgeHang && !t.vexx.onGround; ++i)
      t.Run(Vexx::kStep, kStand);
    return t;
  };
  Try t = fall(kLedge);
  CHECK(t.vexx.action == Action::LedgeHang && t.vexx.CurrentClip(t.settings) == Clip::LedgeCatch && t.vexx.Hands());
  if (!t.vexx.Hands())
    return;
  // His hands are on the edge, 0.6 apart, and he hangs in front of it for as long as he likes.
  const auto place = [](const Try& at, LedgeHands::Side side) { return at.vexx.Hands()->Place(side); };
  CHECK(Near(place(t, LedgeHands::kLeft)[1], 5) && Near(place(t, LedgeHands::kLeft)[0], 0, 0.05f));
  CHECK(Near(place(t, LedgeHands::kRight)[2] - place(t, LedgeHands::kLeft)[2], 0.6f));
  t.Run(3, kStand);
  CHECK(t.vexx.action == Action::LedgeHang && t.vexx.CurrentClip(t.settings) == Clip::LedgeHang);
  CHECK(Near(t.vexx.position[0], -0.25f, 0.05f) && Near(t.vexx.position[1], 4.5f) && Near(t.vexx.position[2], 0) &&
        Near(t.vexx.yaw, kCamera));

  // Only at a marked edge, with room below it, and not on the way up
  CHECK(fall(0).vexx.onGround);
  CHECK(fall(kLedge, 3.8f).vexx.onGround && fall(kLedge, 3).vexx.action == Action::LedgeHang);
  Try rises = fall(kLedge, 0, 3);
  CHECK(rises.vexx.action == Action::LedgeHang && rises.highest > 5.1f);
  CHECK(fall(kLedge, 0, 0, 0.8f).vexx.onGround); // too far away

  // Up, and he stands on it. A low ceiling keeps him from it.
  Try up = t;
  up.Run(0.5f, {0, 0, true, false});
  CHECK(up.vexx.action == Action::PullUp && up.Feet() > 4 && up.Feet() < 5 && !up.vexx.Hands());
  up.Run(1, kStand);
  CHECK(up.vexx.action == Action::Idle && up.vexx.onGround && Near(up.Feet(), 5) && up.vexx.position[0] > -0.1f);
  up.Run(0.5f, kRun);
  CHECK(up.vexx.position[0] > 1 && Near(up.Feet(), 5));
  {
    // The animation also carries him forward, onto the ledge, after it has leaned him back a little.
    Try onto = t;
    onto.settings.ledge.pullUpForward = {0, -0.1f, 0.24f};
    const float hands = place(onto, LedgeHands::kLeft)[0];
    onto.Run(Vexx::kStep, {0, 0, true, false});
    float least = 1000;
    onto.Run(1.2f, kStand, [&] { least = std::min(least, onto.vexx.position[0]); });
    // (It ends a picture early, so a little before the end of the way.)
    CHECK(onto.vexx.action == Action::Idle && Near(onto.vexx.position[0], hands + 0.22f, 0.02f) && Near(least, hands - 0.1f, 0.02f));
    // He begins slowly, as his file says for a change of animations.
    const auto value = [](std::string name, double number) { return vexxed::TextPart{std::move(name), "", {number}, {}}; };
    Try slow = t, fast = t;
    slow.settings.transitions = vexxed::Transitions::Read({"actor", "", {}, {{"deft", "", {}, {value("blnd", 4), value("time", 0.2)}}}});
    slow.Run(0.07f, {0, 0, true, false});
    fast.Run(0.07f, {0, 0, true, false});
    CHECK(slow.vexx.action == Action::PullUp && slow.vexx.position[1] < fast.vexx.position[1] - 0.02f && slow.vexx.position[1] > t.vexx.position[1] - 0.25f);
    slow.Run(1.2f, kStand);
    CHECK(slow.vexx.action == Action::Idle && Near(slow.Feet(), 5));
    // Something else than what he holds on to is in his way: it throws him back from the ledge. A part of what he holds does not.
    const auto withRock = [&](bool isOther) {
      Builder level, rock;
      level.Floor(-100, 100, -100, 100, 0, 0);
      level.Box(0, 10, -3, 3, 0, 5, kLedge);
      (isOther ? rock : level).Box(0.45f, 1, -1, 1, 5, 6);
      Try with = t;
      with.world = level.Build();
      if (isOther) {
        rock.Build();
        with.world.Place(with.world.AddMesh(rock.mesh), kNoChange);
      }
      with.settings.ledge.pullUpForward = {0, -0.1f, 0.24f};
      with.Run(Vexx::kStep, {0, 0, true, false});
      bool fell = false;
      with.Run(1.2f, kStand, [&] { fell = fell || (with.vexx.action == Action::Fall && with.vexx.velocity[0] < -3); });
      return fell;
    };
    CHECK(withRock(true) && !withRock(false));
  }
  Try crouches = t;
  crouches.Run(1.2f, {0, 0, true, false, true});
  CHECK(crouches.vexx.action == Action::Crouch);
  Try low = fall(kLedge, 0, 0, 0.6f, 5.8f);
  if (low.vexx.action == Action::LedgeHang) {
    low.Run(0.5f, {0, 0, true, false});
    CHECK(low.vexx.action == Action::LedgeHang);
  }

  // Back and jump: he drops, and does not grab the same ledge at once.
  Try drop = t;
  drop.Run(0.2f, {0, -1, true, true});
  CHECK(drop.vexx.action == Action::Fall && drop.vexx.position[0] < -0.4f);
  drop.Run(1.5f, kStand);
  CHECK(drop.vexx.onGround && Near(drop.Feet(), 0));

  // To the side: his body follows his hands, and at the end of the ledge he goes on around the corner.
  for (const float way : {-1.0f, 1.0f}) {
    Try side = t;
    side.Run(1, {way, 0, false, false});
    CHECK(side.vexx.action == (way < 0 ? Action::ShimmyLeft : Action::ShimmyRight));
    CHECK(side.vexx.position[2] * way > 0.3f && side.vexx.position[2] * way < 2 && Near(side.vexx.position[1], 4.5f, 0.05f));
    side.Run(0.3f, kStand);
    CHECK(side.vexx.action == Action::LedgeHang);
    side.Run(4, {way, 0, false, false});
    CHECK(side.vexx.Hands() && side.vexx.position[0] > 0.5f && side.vexx.position[2] * way > 3 && Near(side.vexx.position[1], 4.5f, 0.05f));
  }
}

// The first bones of the tail in Dragonsreach: at each joint a small dip crosses the way up. He runs through without getting stuck.
static void TestJoints() {
  // Distance along the way and height, as in the level
  constexpr float kShape[][2] = {{0, 0},           {2, 0.648f},      {2.947f, 0.864f}, {3.13f, 0.695f},  {3.361f, 0.814f}, {3.813f, 1.001f},
                                 {3.972f, 1.108f}, {4.109f, 1.208f}, {7.553f, 1.202f}, {7.635f, 1.081f}, {7.785f, 1.006f}, {8.226f, 1.039f},
                                 {8.381f, 1.19f},  {8.493f, 1.278f}, {9.147f, 1.647f}, {10.117f, 1.975f}, {40, 1.975f}};
  Builder level;
  level.Floor(-50, 0, -50, 50, 0, 0);
  for (std::size_t i = 1; i < std::size(kShape); ++i)
    level.Floor(kShape[i - 1][0], kShape[i][0], -50, 50, kShape[i - 1][1], kShape[i][1]);
  // How his steps fall on the joints decides how much they hold him, so he starts from different places.
  for (int i = 0; i < 10; ++i) {
    Try t(level.Build(), {-3 + 0.01f * static_cast<float>(i), 0, 0});
    t.Run(0.65f, kRun);
    float slowest = 100;
    t.Run(3, kRun, [&] { slowest = std::min(slowest, Length(t.vexx.velocity)); });
    CHECK(slowest > 2 && t.vexx.position[0] > 15);
  }

  // The picture does not jump there: the camera never looks up or down much faster or slower than one step before.
  const SolidWorld world = level.Build();
  const VexxSettings settings;
  Play play({-3, kSole, 0}, kCamera, -20);
  float before = 0, turnBefore = 0, jolt = 0;
  for (int i = 0; i < 220; ++i) {
    play.Update(settings, world, kRun, {}, 1.0f / 60);
    const Vector way = play.Camera().lookAt - play.Camera().eye;
    const float tilt = std::atan2(way[1], std::hypot(way[0], way[2])) * 180 / kPi, turn = tilt - before;
    if (i > 1)
      jolt = std::max(jolt, std::fabs(turn - turnBefore));
    before = tilt;
    turnBefore = turn;
  }
  CHECK(jolt < 0.5f && play.Get().position[0] > 10);
}

static void TestSlopes() {
  // Up and down 40 degrees
  Builder level;
  const float height = 5 * std::tan(40 * kPi / 180);
  level.Floor(-50, 2, -50, 50, 0, 0);
  level.Floor(2, 7, -50, 50, 0, height);
  level.Floor(7, 9, -50, 50, height, height);
  level.Floor(9, 14, -50, 50, height, 0);
  level.Floor(14, 80, -50, 50, 0, 0);
  Try t(level.Build(), {0, 0, 0});
  int inAir = 0;
  t.Run(5, kRun, [&] { inAir += !t.vexx.onGround; });
  CHECK(t.vexx.position[0] > 16 && Near(t.Feet(), 0) && Near(t.highest, height, 0.05f) && inAir == 0);

  // 55 degrees are too steep: he does not get up, and slides down when he lands there.
  Builder steep;
  steep.Floor(-50, 2, -50, 50, 0, 0);
  steep.Floor(2, 12, -50, 50, 0, 10 * std::tan(55 * kPi / 180));
  Try s(steep.Build(), {0, 0, 0});
  s.Run(3, kRun);
  CHECK(s.vexx.position[0] < 2.3f && Near(s.Feet(), 0, 0.1f));
  s.vexx.position = {6, 8, 0};
  s.vexx.onGround = false;
  s.vexx.action = Vexx::Action::Fall;
  s.Run(3, kStand);
  CHECK(s.vexx.position[0] < 2.3f && Near(s.Feet(), 0, 0.1f) && s.vexx.onGround);

  // Slippery: he slides down by himself and does not go faster than allowed.
  Builder ice;
  ice.Floor(-100, 0, -50, 50, 0, 0);
  ice.Floor(0, 100, -50, 50, 0, 60, CollisionMesh::Face::kSlippery);
  Try i(ice.Build(), {50, 30, 0});
  CHECK(i.vexx.action == Vexx::Action::Slide);
  float fastest = 0;
  bool left = false;
  i.Run(20, kStand, [&] {
    fastest = std::max(fastest, Length(i.vexx.velocity));
    left = left || (i.vexx.position[0] > 1 && !i.vexx.onGround);
  });
  CHECK(!left && fastest > 5 && fastest <= 15.01f && i.vexx.position[0] < 0);
  CHECK(i.vexx.action == Vexx::Action::Idle);
}

static void TestFalling() {
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(-5, 0, -5, 5, 0, 30);
  VexxSettings settings;
  // From an edge, with one second and more of falling: he lands hard and cannot move for a while.
  Try t(level.Build(), {-1, 30, 0});
  t.Run(0.8f, kRun);
  CHECK(t.vexx.action == Vexx::Action::Fall);
  while (!t.vexx.onGround)
    t.Run(Vexx::kStep, kStand);
  CHECK(t.vexx.action == Vexx::Action::LandHard && t.vexx.CurrentClip(settings) == Clip::LandHard);
  const float x = t.vexx.position[0];
  t.Run(0.4f, kRun);
  CHECK(Near(t.vexx.position[0], x));
  t.Run(1, kRun);
  CHECK(t.vexx.position[0] > x + 1);
  // Standing with less than half of his feet on an edge, he slips off.
  Try e(level.Build(), {0.15f, 30, 0});
  e.Run(4, kStand);
  CHECK(Near(e.Feet(), 0));
  // Between two steep slopes he is stuck, but can jump.
  Builder gap;
  gap.Floor(-10, 0, -50, 50, 20, 0);
  gap.Floor(0, 10, -50, 50, 0, 20);
  Try g(gap.Build(), {0.5f, 5, 0});
  g.Run(3, kStand);
  CHECK(g.vexx.onGround && g.vexx.action == Vexx::Action::Idle);
  g.Run(0.1f, {0, 0, true, true});
  CHECK(g.vexx.action == Vexx::Action::Jump);
}

// `Change mode` from a link: every name that makes Vexx do something is known, and a name that nobody has looked at is not. The scene
// warns about those, so a level that needs a mode which the port lacks says so (reactions_part.cpp).
static void TestLinkModes() {
  for (const char* mode : {"open_doors", "gate_blast_start", "put_heart_in_gate", "powerup_finale", "cinema_crouch", "land_splat", "lose_powerup",
                           "get_glide_powerup", "get_stone_powerup", "get_swim_powerup", "fall"}) {
    Vexx vexx;
    vexx.onGround = true;
    vexx.power = Vexx::Power::Glide;
    const Vexx::Action before = vexx.action;
    vexx.ChangePower(mode);
    vexx.Pose(mode);
    CHECK(vexx.action != before || vexx.power != Vexx::Power::Glide || std::string_view(mode) == "fall");
    CHECK(KnowsLinkMode(mode));
  }
  for (const char* mode : {"idle", "IDLE", "shocked", "jump", "pulse_jump", "activate_shaman", "fake_run", "sundial_idle", "sundial_turn_left",
                           "sundial_turn_right", "beast_get_on", "beast_idle", "beast_bumpback", "breakout_lean_left", "breakout_lean_right"})
    CHECK(KnowsLinkMode(mode));
  // Decided to do nothing (docs/notes/links.md): they are known, so they do not warn.
  for (const char* mode : {"walk", "swan_dive", "nudged_intentional", "nudged_unintentional"})
    CHECK(KnowsLinkMode(mode));
  // Modes of his table that no link of the game gives him. If a level or a mod does, the port must say that it does nothing.
  for (const char* mode : {"", "jog", "slash1", "wall_grab", "die", "no_such_mode"})
    CHECK(!KnowsLinkMode(mode));
}

// Rules of movement that the port had differently from the original (section 2 of plans/audit-2026-12-30.md).
static void TestMovementRules() {
  using Action = Vexx::Action;
  constexpr VexxControls kWalk{0, 0.7f, false, false}; // asks for 2.7 m/s: the original's WALK, below 3
  VexxControls crouch;
  crouch.crouchHeld = true;

  // The crouch button in a walk: he crouches where he is. Only from a jog or a run he skids, and so can jump far.
  Try walk(Flat(), {0, 0, 0});
  walk.Run(1, kWalk);
  CHECK(walk.vexx.action == Action::Move && walk.vexx.HorizontalSpeed() < 3);
  walk.Run(Vexx::kStep, crouch);
  CHECK(walk.vexx.action == Action::Crouch);
  Try run(Flat(), {0, 0, 0});
  run.Run(1, kRun);
  run.Run(Vexx::kStep, crouch); // the stick is let go in the same step: his mode is still RUN
  CHECK(run.vexx.action == Action::CrouchedSkid);

  // He can jump while he pushes something.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(5, 6, -5, 5, 0, 5);
    SolidWorld world = level.Build();
    for (std::size_t i = 0; i < world.Objects().size(); ++i)
      world.SetPushable(i);
    Try push(std::move(world), {0, 0, 0});
    push.Run(2, kRun);
    CHECK(push.vexx.action == Action::Push);
    push.Run(Vexx::kStep, {0, 1, true, true});
    CHECK(push.vexx.action == Action::Jump || push.vexx.action == Action::DoubleJump);
  }

  // Air control. A lock of -1 lasts until he lands. After a lock with a time, the control comes back little by little.
  for (const float lock : {-1.0f, 0.3f}) {
    Try air(Flat(), {0, 30, 0});
    air.vexx.LockAirControl(lock);
    CHECK(air.vexx.AirControl() == 0);
    air.Run(0.25f, kRun);
    CHECK(air.vexx.HorizontalSpeed() == 0 && air.vexx.AirControl() == 0);
    air.Run(0.15f, kRun); // 0.4 s
    if (lock < 0) {
      CHECK(air.vexx.HorizontalSpeed() == 0 && air.vexx.AirControl() == 0);
    } else {
      CHECK(air.vexx.AirControl() > 0.2f && air.vexx.AirControl() < 0.9f && air.vexx.HorizontalSpeed() > 0);
      air.Run(1, kRun);
      CHECK(air.vexx.AirControl() == 1);
    }
    while (!air.vexx.onGround)
      air.Run(Vexx::kStep, kRun);
    CHECK(air.vexx.AirControl() == 1);
  }
  // A landing with the stick pushed gives him the wanted speed along the direction of his last step on the ground, not along the one
  // he looks in: something may have turned him in the air (a wall jump, a link).
  {
    Try land(Flat(), {0, 0, 0});
    land.Run(1, kRun);
    const Vector walked = Direction(land.vexx.velocity, {0, 0, 1});
    land.Run(Vexx::kStep, {0, 1, true, true});
    land.Run(0.1f, kRun);
    land.vexx.yaw += 1.5708f;
    land.vexx.velocity[0] = land.vexx.velocity[2] = 0;
    int steps = 0;
    do
      land.Run(Vexx::kStep, kRun);
    while (!land.vexx.onGround && ++steps < 600);
    CHECK(steps > 5 && steps < 600 && std::fabs(Dot(land.vexx.Forward(), walked)) < 0.2f); // he looks another way
    CHECK(Dot(land.vexx.velocity, walked) > 2 * std::fabs(Dot(land.vexx.velocity, land.vexx.Forward())));
  }

  // Whatever he touches in the air ends a lock, not only the ground: a wall that he flies against gives him his steering back.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(3, 4, -20, 20, 0, 80);
    Try wall(level.Build(), {0, 40, 0});
    wall.vexx.LockAirControl(-1);
    wall.vexx.velocity = {6, 0, 0};
    wall.Run(0.2f, {});
    CHECK(wall.vexx.AirControl() == 0 && !wall.vexx.onGround); // not there yet
    wall.Run(0.6f, {});
    CHECK(!wall.vexx.onGround && wall.vexx.position[0] > 2 && wall.vexx.AirControl() == 1);
  }
  // He runs over an edge: his feet are already on their way down, and he falls on with that speed. He does not stop in the air for a
  // step first (measured in the original with the test level: -3.5 m/s in the first step of the fall).
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(-3, 3, -3, 3, 0, 6);
    Try edge(level.Build(), {0, 6, 0});
    float before = 0, first = 1, dropped = 0;
    edge.Run(2, kRun, [&] {
      if (edge.vexx.action == Vexx::Action::Fall && first > 0) {
        first = edge.vexx.velocity[1];
        dropped = before - edge.vexx.position[1];
      }
      before = edge.vexx.position[1];
    });
    CHECK(first < -2.5f && first > -5 && dropped > 0.04f);
  }

  // The same for what does not stop him, such as a pickup that he flies through; not in the step of the lock itself.
  {
    Try through(Flat(), {0, 40, 0});
    through.vexx.LockAirControl(-1);
    through.vexx.Touch();
    CHECK(through.vexx.AirControl() == 0);
    through.Run(0.2f, {});
    CHECK(through.vexx.AirControl() == 0 && !through.vexx.onGround);
    through.vexx.Touch();
    CHECK(through.vexx.AirControl() == 1);
  }
  Try unlocked(Flat(), {0, 30, 0});
  unlocked.vexx.LockAirControl(5);
  unlocked.vexx.LockAirControl(0); // ends it at once
  CHECK(unlocked.vexx.AirControl() == 1);

  // Turning around. Only from a jog or a run, and only when the turn goes to the left, he skids to a stop first.
  const auto turn = [&](float stick, float side) {
    Try t(Flat(), {0, 0, 0});
    t.Run(1.5f, {0, stick, false, false});
    bool skids = false;
    const float a = 170 * kPi / 180;
    t.Run(0.2f, {side * std::sin(a) * stick, std::cos(a) * stick, false, false}, [&] { skids = skids || t.vexx.action == Action::Skid; });
    return skids;
  };
  CHECK(turn(1, -1) && !turn(1, 1));       // a run: to the left, to the right
  CHECK(turn(0.8f, -1) && !turn(0.8f, 1)); // a jog, 4 m/s
  CHECK(!turn(0.7f, -1) && !turn(0.7f, 1)); // a walk

  // Landing with the stick pushed: he has the wanted speed at once, also after a jump on the spot.
  Try lands(Flat(), {0, 0, 0});
  lands.Run(Vexx::kStep, {0, 0, true, true});
  while (lands.vexx.velocity[1] > 0 || lands.Feet() > 0.15f)
    lands.Run(Vexx::kStep, kStand);
  CHECK(lands.vexx.HorizontalSpeed() < 0.1f && !lands.vexx.onGround);
  while (!lands.vexx.onGround)
    lands.Run(Vexx::kStep, kRun);
  CHECK(lands.vexx.action == Action::Move && Near(lands.vexx.HorizontalSpeed(), 6, 0.3f));

  // A hard landing comes also while he carries something, and it falls out of his hands.
  Try heavy(Flat(), {0, 0, 0});
  heavy.vexx.Lift();
  heavy.Run(3, kStand);
  CHECK(heavy.vexx.Carries());
  heavy.vexx.position[1] += 25;
  heavy.vexx.onGround = false;
  heavy.Run(Vexx::kStep, kStand);
  while (!heavy.vexx.onGround)
    heavy.Run(Vexx::kStep, kStand);
  CHECK(heavy.vexx.action == Action::LandHard && !heavy.vexx.Carries());

  // Slippery ground. Also where it is level he slides, and not slower than the least speed of a slide.
  {
    Builder level;
    level.Floor(-100, 20, -100, 100, 0, 0, CollisionMesh::Face::kSlippery);
    level.Floor(20, 200, -100, 100, 0, 0);
    Try ice(level.Build(), {0, 0, 0});
    ice.Run(0.5f, kStand);
    CHECK(ice.vexx.action == Action::Slide && Near(ice.vexx.HorizontalSpeed(), ice.settings.slideLeastSpeed, 1.0f));
    // Where it ends, the slide goes on for a moment. Then he skids low if he is faster than 2 m/s, and has no control.
    ice.vexx.position[0] = 19;
    ice.vexx.velocity = {8, 0, 0};
    bool skidded = false, ran = false, ownClip = false, otherClip = false;
    ice.Run(1.5f, kRun, [&] {
      skidded = skidded || ice.vexx.action == Action::CrouchedSkid;
      ran = ran || (ice.vexx.action == Action::Move && !skidded);
      // SKID_LEFT_FACING: this skid has an animation of its own, not that of the skid from a crouch
      ownClip = ownClip || (ice.vexx.action == Action::CrouchedSkid && ice.vexx.CurrentClip(ice.settings) == Clip::SlideSkid);
      otherClip = otherClip || (ice.vexx.action == Action::CrouchedSkid && ice.vexx.CurrentClip(ice.settings) != Clip::SlideSkid);
    });
    CHECK(ice.vexx.position[0] > 20 && skidded && !ran);
    CHECK(ownClip && !otherClip);
  }
  // Down a slope gravity pulls him as well, and rough ground holds him back. In the original he had 25 m/s one second after 10 m/s on ice of
  // 18 degrees, and 13 m/s one second after 5.5 on a rough slope of 26 degrees.
  for (const float friction : {0.0f, 1.0f}) {
    Builder level;
    level.Floor(-200, 200, -100, 100, 65, -65, CollisionMesh::Face::kSlippery);
    Try ice(level.Build(friction), {-190, 62, 0});
    ice.settings.slideMostSpeed = 30;
    ice.Run(0.2f, kStand);
    ice.vexx.velocity = {9.5f, -3.1f, 0};
    ice.Run(1, kStand);
    const float speed = vector_math::Length(ice.vexx.velocity);
    CHECK(ice.vexx.action == Action::Slide && (friction == 0 ? speed > 19 && speed < 26 : speed > 8 && speed < 11));
  }
  // Who falls off a slide lands in the slide again, without a hard landing.
  {
    Builder level;
    level.Floor(-100, 0, -100, 100, 40, 40, CollisionMesh::Face::kSlippery);
    level.Floor(-100, 200, -100, 100, 0, 0);
    Try drop(level.Build(), {-3, 40, 0});
    drop.vexx.velocity = {8, 0, 0};
    drop.Run(0.2f, kStand);
    CHECK(drop.vexx.action == Action::Slide);
    Action landedAs = Action::Idle;
    bool fell = false;
    for (int i = 0; i < 600 && !(fell && drop.vexx.onGround); ++i) {
      drop.Run(Vexx::kStep, kStand);
      fell = fell || drop.vexx.action == Action::Fall;
      landedAs = drop.vexx.action;
    }
    CHECK(fell && landedAs == Action::Slide && drop.vexx.health == Vexx().health);
  }

  // A moment after he lets go of a ledge he can still jump. The press that let him go is not that jump.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(0, 10, -3, 3, 0, 5, CollisionMesh::Face::kLedge);
    Try hang(level.Build(), {-0.6f, 5, 0});
    hang.vexx = {};
    hang.vexx.position = {-0.6f, 5.6f, 0};
    hang.vexx.yaw = kCamera;
    for (int i = 0; i < 60 && hang.vexx.action != Action::LedgeHang; ++i)
      hang.Run(Vexx::kStep, kStand);
    CHECK(hang.vexx.action == Action::LedgeHang);
    hang.Run(0.5f, kStand);
    Try waits = hang;
    hang.Run(Vexx::kStep, {0, -1, true, true}); // lets go
    CHECK(hang.vexx.action == Action::Fall);
    hang.Run(0.05f, kStand);
    CHECK(hang.vexx.action == Action::Fall); // not by itself
    hang.Run(Vexx::kStep, {0, 0, true, true});
    CHECK(hang.vexx.action == Action::Jump || hang.vexx.action == Action::DoubleJump);
    waits.Run(Vexx::kStep, {0, -1, true, true});
    waits.Run(0.2f, kStand);
    waits.Run(Vexx::kStep, {0, 0, true, true}); // too late
    CHECK(waits.vexx.action == Action::Fall);
  }
}

// Numbers and rules of the original that the port once had wrong. Each one was felt in play.
static void TestOriginalLimits() {
  using Action = Vexx::Action;
  // CGameSettings: nothing moves faster than 40 m/s, and in the small games 12 m/s (CMiniGameReferee::Setup).
  CHECK(Vexx::kMaxSpeed == 40 && Vexx::kMaxSpeedInSmallGame == 12);
  for (const float most : {Vexx::kMaxSpeed, Vexx::kMaxSpeedInSmallGame}) {
    Try fast(Flat(), {0, 50, 0});
    fast.vexx.maxSpeed = most;
    fast.vexx.velocity = {0, 200, 0}; // upwards, where nothing else slows him
    fast.Run(Vexx::kStep, kStand);
    CHECK(Length(fast.vexx.velocity) <= most + 0.01f && Length(fast.vexx.velocity) > most - 1);
  }

  // The time of a fall starts again whenever he does not fall at 1 m/s or faster, and does not count while he cannot steer in the air:
  // what throws him up, or far, does not make the landing hard.
  const auto land = [](int change) {
    Try t(Flat(), {0, 20, 0});
    t.Run(0.8f, kStand);
    if (change == 1)
      t.vexx.velocity[1] = 0;
    if (change == 2)
      t.vexx.LockAirControl(10);
    for (int i = 0; i < 600 && !t.vexx.onGround; ++i)
      t.Run(Vexx::kStep, kStand);
    return t.vexx.action;
  };
  CHECK(land(0) == Action::LandHard);
  CHECK(land(1) != Action::LandHard && land(2) != Action::LandHard);

  // The kick in the air stops his speed over the ground.
  Try kick(Flat(), {0, 0, 0});
  kick.Run(1, kRun);
  kick.Run(0.3f, {0, 1, true, true});
  CHECK(kick.vexx.velocity[0] > 4);
  VexxControls press;
  press.attack = press.attackHeld = true;
  kick.Run(Vexx::kStep, press);
  CHECK(kick.vexx.action == Action::FlareKick && Near(kick.vexx.velocity[0], 0, 0.3f) && Near(kick.vexx.velocity[2], 0, 0.3f));

  // He can strike while he skids.
  Try skid(Flat(), {0, 0, 0});
  skid.Run(1.5f, kRun);
  skid.Run(0.1f, kStand);
  CHECK(skid.vexx.action == Action::Skid);
  skid.Run(Vexx::kStep, press);
  CHECK(skid.vexx.action == Action::Slash1);
}

// Long falls hurt, and a run into a wall throws him back.
static void TestBumps() {
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(-5, 0, -5, 5, 0, 30);
  level.Box(20, 21, -5, 5, 0, 5);
  Try falls(level.Build(), {-1, 30, 0});
  falls.Run(0.8f, kRun);
  falls.Run(3, kStand);
  CHECK(falls.vexx.onGround && falls.vexx.health == Vexx::kMostHealth - 1 && falls.vexx.action == Vexx::Action::Idle);
  Try dies(level.Build(), {-1, 30, 0});
  dies.vexx.health = 1;
  dies.Run(0.8f, kRun);
  dies.Run(3, kStand);
  CHECK(dies.vexx.action == Vexx::Action::DieSquashed && dies.vexx.IsDying());
  Try runs(level.Build(), {10, 0, 0});
  bool isThrownBack = false;
  runs.Run(2.2f, kRun, [&] { isThrownBack = isThrownBack || runs.vexx.action == Vexx::Action::WallKnockback; });
  CHECK(isThrownBack && runs.vexx.health == Vexx::kMostHealth);
  Try walks(level.Build(), {17, 0, 0});
  isThrownBack = false;
  walks.Run(3, {0, 0.7f}, [&] { isThrownBack = isThrownBack || walks.vexx.action == Vexx::Action::WallKnockback; });
  CHECK(!isThrownBack);
}

// Walking straight against a wall, he turns his back to it. He moves along it to its corner, looks around it, and leaves it when the stick does.
static void TestSneaking() {
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(5, 6, -5, 5, 0, 5);
  Try t(level.Build(), {4, 0, 0});
  t.Run(1, {0, 0.8f});
  CHECK(t.vexx.action == Vexx::Action::WallSneak && std::fabs(std::remainder(t.vexx.yaw - kCamera, 2 * kPi)) > 3.1f);
  t.Run(1, {0.8f, 0.5f}); // as the camera sees it, to the right: that is his left
  CHECK(t.vexx.action == Vexx::Action::WallSneakLeft && t.vexx.position[2] > 0.3f);
  t.Run(12, {0.8f, 0.5f});
  CHECK(t.vexx.action == Vexx::Action::WallPeekLeft && Near(t.vexx.position[2], 4.5f, 0.1f));
  t.Run(0.1f, {0, -1});
  t.Run(0.5f, {0, -1});
  CHECK(t.vexx.action == Vexx::Action::Move && t.vexx.position[0] < 4);
}

// He lifts something, walks and jumps with it, and throws it. On a slide or when something hits him, he drops it.
static void TestCarrying() {
  using Action = Vexx::Action;
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(12, 14, -20, 20, 0, 5);
  Try t(level.Build(), {0, 0, 0});
  t.settings.carrySpeed = 5.5f; // as in jinx.atr
  CHECK(t.vexx.CanLift());
  t.vexx.Lift();
  CHECK(t.vexx.Carries() && !t.vexx.CanLift());
  t.Run(3, {});
  CHECK(t.vexx.action == Action::CarryIdle && t.vexx.Carries());
  t.Run(1, kRun);
  CHECK(t.vexx.action == Action::CarryWalk && Near(t.vexx.HorizontalSpeed(), 5.5f, 0.05f));
  t.highest = 0;
  t.Run(0.2f, {0, 1, true, true});
  CHECK(t.vexx.action == Action::CarryJump && t.vexx.Carries());
  t.Run(2, kRun); // into the wall, which he neither grabs nor leans against
  CHECK(t.vexx.Carries() && t.vexx.onGround && t.vexx.action == Action::CarryWalk && t.highest > 1);
  VexxControls attack{};
  attack.attack = true;
  t.Run(0.2f, attack);
  CHECK(t.vexx.action == Action::Throw && t.vexx.Carries());
  t.Run(0.2f, {});
  CHECK(!t.vexx.Carries() && t.vexx.Threw());
  t.Run(3, {});
  CHECK(t.vexx.action == Action::Idle);
  // In the air it flies at once.
  t.vexx.Lift();
  t.Run(3, {});
  t.Run(0.2f, {0, 0, true, true});
  t.Run(0.05f, attack);
  CHECK(!t.vexx.Carries() && t.vexx.Threw() && t.vexx.action == Action::ThrowInAir);
  t.Run(3, {});
  CHECK(t.vexx.action == Action::Idle && t.vexx.onGround);
  // It is gone, or he is hurt.
  t.vexx.Lift();
  t.Run(3, {});
  t.vexx.LoseBurden();
  CHECK(t.vexx.action == Action::Idle && !t.vexx.Carries());
  t.vexx.Lift();
  t.vexx.Hurt(t.settings, t.vexx.position + Vector{1, 0, 0}, 1);
  t.Run(0.05f, {});
  CHECK(!t.vexx.Carries() && !t.vexx.Threw());
}

// What does not give way throws him back a little: at first with 10 a second, and after 0.2 seconds not any more.
static void TestBouncing() {
  const SolidWorld world = Flat();
  VexxSettings settings;
  Vexx vexx;
  vexx.position = {0, kSole, 0};
  const auto run = [&] {
    for (int i = 0; i < 30; ++i)
      vexx.Step(settings, world, {}, 0);
  };
  run();
  const Vector before = vexx.position;
  vexx.BounceBack({});
  run();
  CHECK(Near(vexx.position[2] - before[2], 0.9f, 0.15f) && Near(vexx.position[0], before[0])); // he looks along -z
  const Vector there = vexx.position;
  vexx.BounceBack(there + Vector{1, 0, 0}); // away from something at his right
  run();
  CHECK(vexx.position[0] < there[0] - 0.7f);
}

// On a seat he only does what links tell him. When he gets up, nothing is solid for him for a moment.
static void TestSitting() {
  const SolidWorld world = Flat();
  const VexxSettings settings;
  Play play({0, kSole, 0}, 0, -100);
  const auto step = [&](const VexxControls& controls) { play.Update(settings, world, controls, {}, Vexx::kStep); };
  VexxControls runs;
  runs.forward = 1;
  runs.jump = true;
  play.Sit("beast_get_on");
  for (int i = 0; i < 20; ++i) {
    play.StaySeated();
    step(runs);
  }
  CHECK(play.Get().SeatMode() == "beast_get_on" && Near(play.Get().position[2], 0) && play.Get().velocity == Vector{});
  play.Sit("beast_idle");
  play.StaySeated();
  step({});
  CHECK(play.Get().SeatMode() == "beast_idle");
  play.JumpHigh(settings);
  step({});
  CHECK(play.Get().SeatMode().empty() && play.Get().action == Vexx::Action::HighJump && play.Get().position[1] > kSole);
  Play other({0, kSole, 0}, 0, -100);
  for (int i = 0; i < 60; ++i) {
    other.PassThrough();
    other.Update(settings, world, {}, {}, Vexx::kStep);
  }
  CHECK(other.Get().position[1] < kSole - 0.3f);
}

// The player looks around over his shoulder: his body follows the view, the view stays between its limits, and at the end the usual camera is back.
static void TestLooking() {
  SolidWorld world = Flat();
  VexxSettings settings;
  vexxed::Play play({0, kSole + 0.01f, 0}, 0, -100);
  const auto run = [&](float seconds, const VexxControls& controls) {
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
      play.Update(settings, world, controls, {}, Vexx::kStep);
  };
  run(0.5f, {});
  play.ToggleLook();
  CHECK(play.IsLooking() && play.Get().action == Vexx::Action::LookAround);
  run(1, {});
  vexxed::Matrix view = play.View();
  const auto eye = [&] { // where the camera is, from its view
    view = play.View();
    Vector place{};
    for (std::size_t i = 0; i < 3; ++i)
      for (std::size_t j = 0; j < 3; ++j)
        place[i] -= view[j][i] * view[j][3];
    return place;
  };
  const Vector before = eye();
  CHECK(Near(before[0], 0.75f, 0.02f) && Near(before[1] - play.Get().position[1], 0.8f, 0.02f) && Near(before[2], 1.5f, 0.02f));
  run(1, {1, 0, false, false}); // the stick turns the view, and does not move him
  run(1, {});
  CHECK(Near(play.Get().yaw, -kPi / 2, 0.02f) && Near(play.Get().position[0], 0) && Near(play.Get().position[2], 0));
  run(2, {0, 1, false, false});
  const float up = -play.View()[2][1]; // the direction of the view, upwards
  CHECK(up > 0.9f);
  play.ToggleLook();
  run(1, {});
  CHECK(!play.IsLooking() && play.Get().action == Vexx::Action::Idle);
  const Vector after = eye(); // he looks along +x, and so the usual camera is at -x
  CHECK(after[0] < -2 && std::fabs(after[2]) < 0.5f);
  run(1, kRun);
  play.ToggleLook(); // not while he runs
  CHECK(!play.IsLooking());
  run(1, {});
  play.ToggleLook();
  play.Hurt(settings, {0, 0, 0}, 1); // something happens to him
  run(0.1f, {});
  CHECK(!play.IsLooking() && play.Get().action != Vexx::Action::LookAround);
}

// Against a wall that can be pushed he pushes, until the stick lets go. It does not throw him back.
static void TestPushing() {
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(5, 6, -5, 5, 0, 5);
  SolidWorld world = level.Build();
  for (std::size_t i = 0; i < world.Objects().size(); ++i)
    world.SetPushable(i);
  Try t(std::move(world), {0, 0, 0});
  t.Run(2, kRun);
  CHECK(t.vexx.action == Vexx::Action::Push && Near(t.vexx.position[0], 5 - 0.3f, 0.02f));
  t.Run(0.5f, {});
  CHECK(t.vexx.action == Vexx::Action::Idle);
}

// Crouching and attacking while he runs: he dashes ahead into the uppercut.
static void TestDash() {
  Try t(Flat(), {0, 0, 0});
  t.Run(1.5f, kRun);
  const float from = t.vexx.position[0];
  VexxControls dash = kRun;
  dash.crouchHeld = true;
  t.Run(0.05f, dash);
  CHECK(t.vexx.action == Vexx::Action::CrouchedSkid);
  dash.attack = true;
  t.Run(0.02f, dash);
  CHECK(t.vexx.action == Vexx::Action::Uppercut);
  dash.attack = false;
  t.Run(0.4f, dash);
  CHECK(t.vexx.position[0] - from > 3 && t.vexx.position[0] - from < 6);
}

static void TestPlay() {
  const SolidWorld world = Flat();
  const VexxSettings settings;
  // The same time in other parts gives the same steps, and a short press is not lost between two of them.
  Play slow({0, kSole, 0}, 0, -20), fast({0, kSole, 0}, 0, -20);
  bool jumped = false;
  for (int i = 0; i < 300; ++i)
    fast.Update(settings, world, {0, 1, i == 201, i > 200}, {}, 1.0f / 240);
  jumped = fast.Get().action == Vexx::Action::Fall || fast.Get().position[1] > kSole + 0.1f;
  CHECK(jumped);
  for (int i = 0; i < 30; ++i)
    slow.Update(settings, world, {0, 1, false, false}, {}, 1.0f / 30);
  CHECK(slow.Get().position[2] < -3 && Near(slow.Get().position[0], 0)); // he looks towards smaller z at 0
  // His feet are on the ground, and the camera is behind him and sees him in the middle.
  const Matrix place = slow.Place();
  CHECK(Near(place[1][3], 0));
  const Vector seen = Transform(slow.View(), {place[0][3], 0.6f, place[2][3]});
  CHECK(Near(seen[0], 0) && seen[2] < -3.5f && seen[2] > -6.5f && std::fabs(seen[1]) < 1);
  // The camera turns around him.
  for (int i = 0; i < 60; ++i)
    slow.Update(settings, world, {}, {1, 0, 0, 0}, 1.0f / 60);
  const Matrix view = slow.View();
  const Vector ahead = {-view[2][0], 0, -view[2][2]};
  CHECK(ahead[0] > 0.2f); // from smaller z to the right: larger x

  // A wall behind him: the camera stays in front of it.
  Builder room;
  room.Floor(-50, 50, -50, 50, 0, 0);
  room.Box(-50, 50, 2, 4, 0, 10);
  const SolidWorld walls = room.Build();
  Play inside({0, kSole, 0}, 0, -20);
  for (int i = 0; i < 120; ++i)
    inside.Update(settings, walls, {}, {}, 1.0f / 60);
  const Matrix v = inside.View();
  float z = 0;
  for (std::size_t row = 0; row < 3; ++row)
    z -= v[row][2] * v[row][3];
  CHECK(z < 1.8f);
  // There it goes to where it has more room.
  const Vector back = Transform(v, inside.Get().position);
  CHECK(Length(back) > 2.4f);

  // Out of the level: again from the start
  Play out({200, kSole, 0}, 0, -20);
  for (int i = 0; i < 90; ++i)
    out.Update(settings, world, {}, {}, 1.0f / 60);
  CHECK(out.Get().position[1] > -20 && Near(out.Get().position[0], 200));
}

static Animation Made(float height, std::size_t frames) {
  Animation animation;
  animation.bones = 1;
  animation.frames = frames;
  animation.framesPerSecond = 10;
  animation.keys.resize(frames);
  for (auto& key : animation.keys)
    key.move = {0, height, 0};
  return animation;
}

static void TestAnimator() {
  VexxAnimator::Animations animations;
  for (std::size_t i = 0; i < kClips; ++i)
    animations[i] = Made(static_cast<float>(i), 11);
  VexxSettings settings;
  const auto value = [](const char* name, double number) { return vexxed::TextPart{name, "", {number}, {}}; };
  settings.transitions = vexxed::Transitions::Read({"actor", "", {}, {{"deft", "", {}, {value("blnd", 4), value("time", 0.2)}}}}); // as in his file
  VexxAnimator animator;
  Vexx vexx;
  vexx.action = Vexx::Action::Idle;
  const auto height = [&](float seconds) { return animator.Update(animations, settings, vexx, seconds)[0].move[1]; };
  CHECK(Near(height(0), static_cast<float>(Clip::Idle)));
  // Between two animations: a mixture at first, then only the new one
  vexx.action = Vexx::Action::Fall;
  const float fall = static_cast<float>(Clip::Fall);
  CHECK(Near(height(0.1f), fall / 2) && Near(height(0.15f), fall));
  // Half way between walking and jogging
  vexx.action = Vexx::Action::Move;
  vexx.averageSpeed = 3;
  height(1);
  CHECK(Near(height(0.1f), (static_cast<float>(Clip::Walk) + static_cast<float>(Clip::Jog)) / 2));
  vexx.averageSpeed = 6;
  CHECK(Near(height(0.1f), static_cast<float>(Clip::Run)));

  // A recorded entrance moves him without stick input, as in Timberdale.
  Vexx actor;
  VexxAnimator playback;
  for (int i = 1; i <= 60; ++i) {
    actor.Perform({6 * i * Vexx::kStep, 0, 0}, 0, true);
    playback.Update(animations, settings, actor, Vexx::kStep);
  }
  CHECK(Near(actor.averageSpeed, 6) && playback.GetShown().clip == Clip::Run);
  for (int i = 1; i <= 60; ++i)
    actor.Perform({6, i * Vexx::kStep, 0}, 0, false);
  playback.Update(animations, settings, actor, Vexx::kStep);
  CHECK(Near(actor.averageSpeed, 0) && playback.GetShown().clip == Clip::Idle);
}

// Vexx in front of a box, x from 0 to 10 and up to 10 high, whose sides he can climb. He jumps at it.
static Try AtWall(std::uint32_t sides = CollisionMesh::Face::kClimbable, std::uint32_t top = 0, float ground = 0) {
  Builder level;
  level.Floor(-100, 100, -100, 100, ground, ground);
  level.Box(0, 10, -5, 5, ground - 1, 10, top, sides);
  Try t(level.Build(), {-1, 0, 0});
  const std::pair<Clip, float> kLengths[] = {
      {Clip::ClimbUp, 1.0f},          {Clip::ClimbLeft, 0.8f},      {Clip::ClimbRight, 0.8f},      {Clip::LeapUpStart, 0.333f},
      {Clip::LeapLeftStart, 0.333f},  {Clip::LeapRightStart, 0.333f}, {Clip::LeapUpCatch, 1.0f},   {Clip::LeapLeftCatch, 1.567f},
      {Clip::LeapRightCatch, 1.567f}, {Clip::ShimmyLeft, 0.8f},     {Clip::ShimmyRight, 0.8f},     {Clip::PullUp, 1.0f},
      {Clip::BarMove, 1.333f}};
  for (const auto& [clip, length] : kLengths)
    t.settings.Get(clip).length = length;
  t.settings.Get(Clip::ClimbUp).speed = 1.25f;
  t.settings.Get(Clip::ClimbLeft).speed = t.settings.Get(Clip::ClimbRight).speed = 1.2f;
  t.settings.Get(Clip::BarMove).speed = 1.5f;
  return t;
}
// Jumps, and waits until he hangs on it.
static void JumpAt(Try& t) {
  t.Run(Vexx::kStep, {0, 1, true, true});
  for (int i = 0; i < 90 && t.vexx.action != Vexx::Action::ClimbCatch && !(i > 5 && t.vexx.onGround); ++i)
    t.Run(Vexx::kStep, {0, 1, false, true});
}

// On a wall, his sounds are those of the wall, and on the ground those of the ground.
static void TestTouchedTypes() {
  constexpr std::uint32_t kGround = 1, kWall = 8;
  Try t = AtWall();
  Builder level;
  level.mesh.materials = {{-1, 0, kGround}, {-1, 0, kWall}};
  level.Floor(-100, 100, -100, 100, 0, 0);
  const std::size_t first = level.mesh.faces.size();
  level.Box(0, 10, -5, 5, -1, 10, 0, CollisionMesh::Face::kClimbable);
  for (std::size_t i = 0; i < level.mesh.faces.size(); ++i)
    level.mesh.faces[i].flags |= i < first ? 1 : 2;
  t.world = level.Build();
  t.Run(0.2f, kStand);
  CHECK(t.vexx.onGround && t.vexx.TouchedTypes() == kGround);
  JumpAt(t);
  t.Run(3, kStand);
  CHECK(t.vexx.action == Vexx::Action::ClimbIdle && t.vexx.TouchedTypes() == kWall && t.vexx.groundTypes == kGround);
}

static void TestClimbing() {
  using Action = Vexx::Action;
  Try t = AtWall();
  JumpAt(t);
  CHECK(t.vexx.action == Action::ClimbCatch && t.vexx.CurrentClip(t.settings) == Clip::LeapUpCatch && t.vexx.Holds());
  if (t.vexx.action != Action::ClimbCatch)
    return;
  // He waits there for as long as he likes, in front of the wall and looking at it.
  t.Run(3, kStand);
  const float height = t.vexx.position[1];
  CHECK(t.vexx.action == Action::ClimbIdle && Near(t.vexx.position[0], -0.2f, 0.05f) && Near(t.vexx.yaw, kCamera));
  const auto holds = t.vexx.Holds();
  CHECK(holds && Near((*holds)[0].place[0], 0) && Near((*holds)[1].place[2] - (*holds)[0].place[2], 0.5f, 0.05f));
  t.Run(1, kStand);
  CHECK(Near(t.vexx.position[1], height, 0.001f));

  // Up, and to both sides. His hands stay on the wall.
  const auto onWall = [](const Try& at) {
    const auto hands = at.vexx.Holds();
    return !hands || (Near((*hands)[0].place[0], 0) && Near((*hands)[1].place[0], 0));
  };
  Try up = t;
  up.Run(3, kRun, [&] { CHECK(onWall(up) && up.vexx.action == Action::ClimbUp); });
  CHECK(up.vexx.position[1] > height + 1.5f && up.vexx.position[1] < height + 7 && Near(up.vexx.position[2], 0, 0.2f));
  for (const float way : {-1.0f, 1.0f}) {
    Try side = t;
    side.Run(2, {way, 0}, [&] { CHECK(onWall(side)); });
    CHECK(side.vexx.action == (way < 0 ? Action::ClimbLeft : Action::ClimbRight));
    CHECK(side.vexx.position[2] * way > 0.8f && side.vexx.position[2] * way < 4 && Near(side.vexx.position[1], height, 0.5f));
    // And on, around the corner of the box, where he looks along z.
    side.Run(8, {way, 0});
    CHECK(side.vexx.Holds() && side.vexx.position[0] > 0.5f && side.vexx.position[2] * way > 5.1f &&
          Near(std::fabs(side.vexx.yaw), way < 0 ? kPi : 0, 0.05f));
  }

  // At the top there is nothing to hold on to, and he stays below it. A marked ledge there takes him over the edge.
  up.Run(8, kRun);
  CHECK(up.vexx.action == Action::ClimbUp && up.vexx.position[1] > 8.5f && up.vexx.position[1] < 10);
  Try over = AtWall(CollisionMesh::Face::kClimbable, CollisionMesh::Face::kLedge);
  JumpAt(over);
  over.Run(12, kRun);
  CHECK(over.vexx.action == Action::LedgeHang && Near(over.vexx.position[1], 9.5f, 0.05f));
  Try stands = over;
  stands.Run(1.5f, {0, 0, true});
  CHECK(stands.vexx.onGround && Near(stands.Feet(), 10));
  // Pulling back brings him from the ledge down onto the wall again.
  over.Run(0.1f, {0, -1});
  CHECK(over.vexx.action == Action::ClimbCatch);

  // Down: he slides, and at the ground he turns around and stands. If the stick is let go, he holds on again.
  Try slides = up;
  slides.Run(1, {0, -1});
  CHECK(slides.vexx.action == Action::ClimbSlide && slides.vexx.position[1] < up.vexx.position[1] - 3);
  Try holdsOn = slides;
  holdsOn.Run(0.2f, kStand);
  CHECK(holdsOn.vexx.action == Action::ClimbCatch && holdsOn.vexx.position[1] > 2);
  for (int i = 0; i < 300 && slides.vexx.action == Action::ClimbSlide; ++i)
    slides.Run(Vexx::kStep, {0, -1});
  CHECK(slides.vexx.action == Action::Idle && std::cos(slides.vexx.yaw - kCamera) < -0.99f);
  slides.Run(0.5f, kStand);
  CHECK(slides.vexx.onGround && Near(slides.Feet(), 0) && slides.vexx.position[0] < -0.29f);

  // Leaps along the wall. He catches it when the button is not held.
  Try leaps = t;
  leaps.Run(0.2f, {0, 1, true});
  CHECK(leaps.vexx.action == Action::ClimbLeapStart && leaps.vexx.CurrentClip(leaps.settings) == Clip::LeapUpStart);
  Try taps = leaps; // let go at once, he catches it where he was
  taps.Run(1.5f, kStand);
  CHECK(taps.vexx.Holds() && Near(taps.vexx.position[1], height, 0.2f));
  leaps.Run(0.5f, {0, 1, false, true});
  leaps.Run(1, kStand);
  CHECK(leaps.vexx.Holds() && leaps.vexx.position[1] > height + 0.8f && leaps.vexx.position[1] < 9.5f);
  for (const float way : {-1.0f, 1.0f}) {
    Try side = t;
    side.Run(0.45f, {way, 0, true, true});
    CHECK(side.vexx.action == Action::ClimbLeap && side.vexx.CurrentClip(side.settings) == (way < 0 ? Clip::LeapLeft : Clip::LeapRight));
    side.Run(0.1f, {way, 0});
    CHECK(side.vexx.action == Action::ClimbCatch && side.vexx.position[2] * way > 0.9f);
  }
  // Without a direction: away from the wall
  Try away = t;
  away.Run(0.2f, {0, 0, true});
  CHECK(away.vexx.action == Action::WallJump && away.vexx.position[0] < -1 && std::cos(away.vexx.yaw - kCamera) < -0.99f);

  // Only a marked wall, and not where he can stand
  Try plain = AtWall(0);
  JumpAt(plain);
  CHECK(plain.vexx.action != Action::ClimbCatch);
  Try walks = AtWall();
  walks.Run(1, kRun);
  CHECK(walks.vexx.onGround && Near(walks.Feet(), 0));
}

static void TestBars() {
  using Action = Vexx::Action;
  // A bar 1.6 wide and 6 long, 3 above the ground, with a wall that he can climb behind it
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(-1, 5, -0.8f, 0.8f, 3, 3.2f, 0, 0, CollisionMesh::Face::kMonkeyBar);
  Try t = AtWall();
  t.world = level.Build();
  t.vexx = {};
  t.vexx.position = {0, kSole + 0.01f, 0};
  t.vexx.yaw = kCamera;
  t.Run(0.1f, kStand);
  t.Run(Vexx::kStep, {0, 0, true, true});
  t.Run(0.8f, {0, 0, false, true});
  CHECK(t.vexx.action == Action::BarHangLeft && Near(t.vexx.position[1], 2.2f));
  t.Run(2, kStand);
  CHECK(t.vexx.action == Action::BarHangLeft && t.vexx.CurrentClip(t.settings) == Clip::BarHangLeft && Near(t.vexx.position[1], 2.2f));
  const auto holds = t.vexx.Holds();
  CHECK(holds && (*holds)[0].isHolding && !(*holds)[1].isHolding && Near((*holds)[0].place[1], 3));

  // Forward, one hand after the other, and then he hangs from one of them.
  Try moves = t;
  moves.Run(1, kRun, [&] { CHECK(moves.vexx.action == Action::BarMove && Near(moves.vexx.position[1], 2.2f, 0.05f)); });
  CHECK(moves.vexx.position[0] > 0.8f && moves.vexx.position[0] < 4);
  Try rests = moves;
  rests.Run(0.5f, kStand);
  CHECK((rests.vexx.action == Action::BarHangLeft || rests.vexx.action == Action::BarHangRight) && Near(rests.vexx.position[1], 2.2f, 0.05f));
  // Back: he turns around at once.
  Try back = moves;
  back.Run(0.5f, {0, -1});
  CHECK(back.vexx.action == Action::BarMove && back.vexx.position[0] < moves.vexx.position[0] && std::cos(back.vexx.yaw - kCamera) < -0.9f);
  // At its end he finds nothing more, and falls after 0.4 seconds. With the button he lets go at once.
  float farthest = 0, aside = 0;
  bool waited = false;
  moves.Run(5, kRun, [&] {
    waited = waited || (moves.vexx.action == Action::BarMove && moves.vexx.position[0] == farthest);
    aside = std::max(aside, std::fabs(moves.vexx.position[2]));
    farthest = moves.vexx.action == Action::BarMove ? std::max(farthest, moves.vexx.position[0]) : farthest;
  });
  CHECK(aside < 0.2f); // his hands do not drift to the side
  CHECK(waited && farthest > 4.8f && farthest < 5.2f && moves.vexx.action != Action::BarMove);
  t.Run(0.1f, {0, 0, true});
  CHECK(t.vexx.action == Action::Fall);
  t.Run(1, kStand);
  CHECK(t.vexx.onGround);
}

static bool HoldsPole(const Vexx& vexx) { return vexx.action >= Vexx::Action::PoleIdle && vexx.action <= Vexx::Action::PoleSlide; }

// Rules of walls, bars, poles and ledges that the port once had differently (plans/audit-2026-12-30.md, section 3).
static void TestClimbingRules() {
  using Action = Vexx::Action;
  const VexxControls kAttack{0, 0, false, false, false, true, true};
  // The attack button lets go of a wall: 3 m/s away from it, and for half a second no attack in the air.
  {
    Try t = AtWall();
    JumpAt(t);
    t.Run(1.5f, kStand);
    CHECK(t.vexx.action == Action::ClimbIdle);
    t.Run(Vexx::kStep, kAttack);
    CHECK(t.vexx.action == Action::Fall && Near(t.vexx.velocity[0], -3, 0.5f));
    t.Run(2 * Vexx::kStep, kStand);
    t.Run(Vexx::kStep, kAttack);
    t.Run(3 * Vexx::kStep, kStand);
    CHECK(t.vexx.action == Action::Fall);
  }
  // And of bars.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(-1, 5, -0.8f, 0.8f, 3, 3.2f, 0, 0, CollisionMesh::Face::kMonkeyBar);
    Try t = AtWall();
    t.world = level.Build();
    t.vexx = {};
    t.vexx.position = {0, kSole + 0.01f, 0};
    t.vexx.yaw = kCamera;
    t.Run(0.1f, kStand);
    t.Run(Vexx::kStep, {0, 0, true, true});
    t.Run(0.8f, {0, 0, false, true});
    CHECK(t.vexx.action == Action::BarHangLeft);
    t.Run(Vexx::kStep, kAttack);
    CHECK(t.vexx.action == Action::Fall);
  }
  // A wall that he only touches is not taken with less than 1.9 of room below his middle.
  for (const float height : {1.0f, 3.5f}) {
    Try t = AtWall();
    t.vexx = {};
    t.vexx.position = {-0.6f, kSole + height, 0};
    t.vexx.yaw = kCamera;
    bool caught = false;
    t.Run(1.5f, kRun, [&] { caught = caught || t.vexx.action == Action::ClimbCatch; });
    CHECK(caught == (height > 1.9f - kSole));
  }
  // From a wall onto bars he keeps his direction, but only until the first swing ends.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(0, 10, -5, 5, -1, 10, 0, CollisionMesh::Face::kClimbable);
    level.Box(-4, 0, -2, 2, 4, 4.2f, 0, 0, CollisionMesh::Face::kMonkeyBar);
    Try t = AtWall();
    t.world = level.Build();
    JumpAt(t);
    for (int i = 0; i < 300 && !t.vexx.HangsStill(); ++i)
      t.Run(Vexx::kStep, kRun);
    CHECK(t.vexx.HangsStill() && std::cos(t.vexx.yaw - kCamera) < -0.9f); // he has turned his back to the wall
    // Without the wall, which is in his way here.
    Builder open;
    open.Floor(-100, 100, -100, 100, 0, 0);
    open.Box(50, 60, -5, 5, -1, 10, 0, CollisionMesh::Face::kClimbable);
    open.Box(-4, 0, -2, 2, 4, 4.2f, 0, 0, CollisionMesh::Face::kMonkeyBar);
    t.world = open.Build();
    float yaw = t.vexx.yaw;
    t.Run(0.4f, {1, 0});
    CHECK(t.vexx.action == Action::BarMove && Near(t.vexx.yaw, yaw)); // sideways, and he does not turn
    t.Run(1, kStand);
    CHECK(t.vexx.HangsStill());
    yaw = t.vexx.yaw;
    t.Run(0.8f, {1, 0});
    CHECK(t.vexx.action == Action::BarMove && std::fabs(std::remainder(t.vexx.yaw - yaw, 2 * kPi)) > 1);
  }
  // In the jump that cancels an attack he takes a ledge.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(0, 10, -3, 3, 0, 100, CollisionMesh::Face::kLedge);
    Try t(level.Build(), {-0.75f, 164.25f, 0});
    t.settings.Get(Clip::CancelJump).length = 30;
    t.Run(t.settings.diveTime + 0.1f, kStand);
    t.Run(Vexx::kStep, kAttack);
    t.Run(0.1f, kStand);
    CHECK(t.vexx.action == Action::Dive);
    t.Run(Vexx::kStep, {0, 0, true, true});
    CHECK(t.vexx.action == Action::CancelJump);
    Action from = Action::Idle;
    for (int i = 0; i < 600 && !t.vexx.onGround && t.vexx.action != Action::LedgeHang; ++i) {
      from = t.vexx.action;
      t.Run(Vexx::kStep, kStand);
    }
    CHECK(t.vexx.action == Action::LedgeHang && from == Action::CancelJump);
  }
  // Gliding: a net is not taken, a ledge is, and he keeps his wings.
  {
    Try net = AtWall();
    net.vexx = {};
    net.vexx.position = {-6, 8, 0};
    net.vexx.yaw = kCamera;
    net.vexx.power = Vexx::Power::Glide;
    bool caught = false, glided = false;
    net.Run(3, kStand, [&] {
      caught = caught || net.vexx.action == Action::ClimbCatch || net.vexx.action == Action::ClimbIdle;
      glided = glided || net.vexx.IsGliding();
    });
    CHECK(glided && !caught && net.vexx.power == Vexx::Power::None);
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(0, 10, -3, 3, 0, 6, CollisionMesh::Face::kLedge);
    Try ledge(level.Build(), {-1.2f, 7.75f, 0});
    ledge.vexx.power = Vexx::Power::Glide;
    bool wasGliding = false;
    for (int i = 0; i < 240 && ledge.vexx.action != Action::LedgeHang && !ledge.vexx.onGround; ++i) {
      wasGliding = ledge.vexx.IsGliding();
      ledge.Run(Vexx::kStep, kStand);
    }
    CHECK(ledge.vexx.action == Action::LedgeHang && wasGliding && ledge.vexx.power == Vexx::Power::Glide);
  }
  // Something comes over his head while he pulls himself up: he falls back.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    level.Box(0, 10, -3, 3, 0, 5, CollisionMesh::Face::kLedge);
    Try t(level.Build(), {-0.6f, 5.6f, 0});
    t.settings.Get(Clip::PullUp).length = 1;
    t.Run(2, kStand);
    CHECK(t.vexx.action == Action::LedgeHang);
    Try free = t;
    free.Run(Vexx::kStep, {0, 0, true, true});
    free.Run(1.5f, kStand);
    CHECK(free.vexx.action == Action::Idle && free.Feet() > 4.9f);
    t.Run(Vexx::kStep, {0, 0, true, true});
    t.Run(0.1f, kStand);
    CHECK(t.vexx.action == Action::PullUp);
    Builder roofed;
    roofed.Floor(-100, 100, -100, 100, 0, 0);
    roofed.Box(0, 10, -3, 3, 0, 5, CollisionMesh::Face::kLedge);
    roofed.Box(-2, 0.5f, -3, 3, t.vexx.position[1] + 0.8f, t.vexx.position[1] + 1.2f);
    t.world = roofed.Build();
    bool fell = false;
    t.Run(1.5f, kStand, [&] { fell = fell || t.vexx.action == Action::Fall; });
    CHECK(fell && t.Feet() < 1);
  }
  // For a tenth of a second after a leap along the wall begins, the attack button does nothing.
  for (const int wait : {0, 12}) {
    Try t = AtWall();
    JumpAt(t);
    t.Run(1.5f, kStand);
    t.Run(Vexx::kStep, {0, 1, true, true});
    for (int i = 0; i < 60 && t.vexx.action != Action::ClimbLeap; ++i)
      t.Run(Vexx::kStep, {0, 1, false, true});
    CHECK(t.vexx.action == Action::ClimbLeap);
    for (int i = 0; i < wait; ++i)
      t.Run(Vexx::kStep, {0, 1, false, true});
    t.Run(Vexx::kStep, {0, 1, false, true, false, true, true});
    CHECK(t.vexx.action == (wait == 0 ? Action::ClimbLeap : Action::FlareKick));
  }
  // Poles: a quarter of a second after a leap from the side of one he can take the next, also on the way up.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    Try t(level.Build(), {-3, 0, 0});
    t.world.SetPoles({{{0, 6, 0}, 6}, {{-1.5f, 6, 0}, 6}});
    t.vexx.position = {-0.5f, 3, 0};
    for (int i = 0; i < 120 && !HoldsPole(t.vexx); ++i)
      t.Run(Vexx::kStep, kRun);
    CHECK(HoldsPole(t.vexx) && t.vexx.position[0] > -0.5f);
    t.Run(0.3f, kStand);
    t.Run(Vexx::kStep, {0, -1, true, true});
    CHECK(t.vexx.action == Action::PoleLeap);
    float upSpeed = -100;
    for (int i = 0; i < 200 && !t.vexx.onGround && !HoldsPole(t.vexx); ++i) {
      upSpeed = t.vexx.velocity[1];
      t.Run(Vexx::kStep, {0, -1, false, true});
    }
    CHECK(HoldsPole(t.vexx) && upSpeed > 0 && t.vexx.position[0] < -1);
  }
}

static void TestPoles() {
  using Action = Vexx::Action;
  // A pole from the ground to a height of 8. He runs to it from 3 away.
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  Try t(level.Build(), {-3, 0, 0});
  t.world.SetPoles({{{0, 4, 0}, 4}});
  t.settings.Get(Clip::PoleOnto).length = 1.833f;
  t.settings.Get(Clip::PoleLand).length = 0.867f;
  for (int i = 0; i < 120 && !HoldsPole(t.vexx); ++i)
    t.Run(Vexx::kStep, kRun);
  CHECK(t.vexx.action == Action::PoleClimb); // the stick is still pushed, so he climbs at once
  t.Run(1, kStand);
  CHECK(t.vexx.action == Action::PoleIdle && t.vexx.CurrentClip(t.settings) == Clip::PoleIdleLeft);
  const float height = t.vexx.position[1];
  CHECK(Near(t.vexx.position[0], -0.07f) && Near(t.vexx.yaw, kCamera) && height > 0.8f && height < 1.1f);
  {
    Try sounds = t;
    constexpr std::uint32_t kMetal = 4;
    Pole metal{{0, 4, 0}, 4};
    metal.types = kMetal;
    sounds.world.SetPoles({metal});
    CHECK(sounds.vexx.TouchedTypes() == sounds.vexx.groundTypes);
    for (int i = 0; i < 60 && sounds.vexx.action != Action::PoleClimb; ++i)
      sounds.Run(Vexx::kStep, kRun);
    CHECK(sounds.vexx.action == Action::PoleClimb && sounds.vexx.TouchedTypes() == kMetal);
  }

  // The pole moves and turns, and takes him along. When it is gone, he falls.
  Try rides = t;
  vexxed::Pole pole = rides.world.Poles()[0];
  pole.object = 5;
  rides.world.SetPoles({pole});
  vexxed::Matrix place = {{{0, 0, 1, 2}, {0, 8, 0, 5}, {-1, 0, 0, 0}}}; // a quarter turn, 2 to the side and 1 higher
  rides.world.MovePole(4, place); // another one
  rides.Run(0.1f, kStand);
  CHECK(Near(rides.vexx.position[0], t.vexx.position[0]));
  rides.world.MovePole(5, place);
  rides.Run(0.1f, kStand);
  CHECK(Near(rides.vexx.yaw, t.vexx.yaw + kPi / 2) && Near(rides.vexx.position[1], height + 1) && Near(rides.vexx.position[0], 2, 0.1f));
  rides.world.SetPole(5, false);
  rides.Run(0.1f, kStand);
  CHECK(rides.vexx.action == Action::Fall);

  // Up, at 3 a second for two thirds of the time. When he stops, one of his hands is above the other.
  Try up = t;
  up.Run(1.5f, kRun);
  CHECK(up.vexx.action == Action::PoleClimb && up.vexx.position[1] > height + 2 && up.vexx.position[1] < height + 4);
  up.Run(0.5f, kStand);
  CHECK(up.vexx.action == Action::PoleIdle && !up.vexx.Holds());
  // Around it: half a turn in half a second
  Try around = up;
  around.Run(0.5f, {1, 0});
  CHECK(around.vexx.action == Action::PoleIdle && Near(around.vexx.position[0], 0.07f) && Near(around.vexx.position[1], up.vexx.position[1]));
  // Down to the ground: he turns around and steps away from it.
  Try down = up;
  down.Run(0.3f, {0, -1});
  CHECK(down.vexx.action == Action::PoleSlide && Near(down.vexx.position[1], up.vexx.position[1] - 0.87f, 0.1f));
  for (int i = 0; i < 240 && down.vexx.action == Action::PoleSlide; ++i)
    down.Run(Vexx::kStep, {0, -1});
  down.Run(1, kStand);
  CHECK(down.vexx.action == Action::Idle && down.vexx.onGround && Near(down.Feet(), 0) && down.vexx.position[0] < -0.3f);

  // Away from its side
  Try leaps = up;
  leaps.Run(0.1f, {0, 0, true, true});
  CHECK(leaps.vexx.action == Action::PoleLeap && leaps.vexx.CurrentClip(leaps.settings) == Clip::Jump);
  CHECK(leaps.vexx.velocity[0] < -4 && leaps.vexx.velocity[1] > 7 && std::cos(leaps.vexx.yaw - kCamera) < -0.99f);

  // Up to the top: his animation carries him there, and he stays. From there he jumps where the stick points.
  Try top = up;
  bool wasOnWay = false;
  top.Run(6, kRun, [&] { wasOnWay = wasOnWay || top.vexx.action == Action::PoleOnto; });
  CHECK(wasOnWay && top.vexx.action == Action::PoleSit && top.vexx.CurrentClip(top.settings) == Clip::PoleSit && Near(top.Feet(), 8));
  top.Run(2, kStand);
  CHECK(top.vexx.action == Action::PoleSit && Near(top.vexx.position[0], 0) && Near(top.Feet(), 8));
  top.Run(0.1f, {1, 0, true, true});
  CHECK(top.vexx.action == Action::PoleLeap && top.vexx.velocity[2] > 4 && top.vexx.velocity[1] > 8);

  // Whoever falls on its top lands there.
  Try lands = t;
  lands.vexx = {};
  lands.vexx.position = {0.3f, 9.5f, 0};
  lands.Run(0.5f, kStand);
  CHECK(lands.vexx.action == Action::PoleSit && lands.vexx.CurrentClip(lands.settings) == Clip::PoleLand && Near(lands.Feet(), 8));

  // Its lower end is in something steep: he gets off there, too.
  Builder steep;
  steep.Floor(-20, 20, -20, 20, 40, -40);
  Try slips = t;
  slips.world = steep.Build();
  slips.world.SetPoles({{{0, 4, 0}, 4}});
  slips.vexx = {};
  slips.vexx.position = {0.5f, 4, 0};
  bool letGo = false;
  slips.Run(4, {0, -1}, [&] { letGo = letGo || slips.vexx.action == Action::Idle || slips.vexx.action == Action::Fall; });
  CHECK(letGo);

  // One that ends in the air: he falls from its lower end. A ceiling stops him.
  Builder other;
  other.Floor(-100, 100, -100, 100, 0, 0);
  other.Box(-2, 2, -2, 2, 7, 8);
  Try ends = t;
  ends.world = other.Build();
  ends.world.SetPoles({{{0, 6, 0}, 3}});
  ends.vexx = {};
  ends.vexx.position = {-0.5f, 5, 0};
  ends.Run(0.1f, kStand);
  CHECK(ends.vexx.action == Action::PoleIdle);
  Try below = ends;
  below.Run(4, kRun);
  CHECK(below.vexx.position[1] < 6.5f && below.vexx.position[1] > 5.5f && below.vexx.action != Action::PoleSit);
  bool fell = false;
  ends.Run(2, {0, -1}, [&] { fell = fell || ends.vexx.action == Action::Fall; });
  CHECK(fell);
}

static void TestAttacks() {
  using Action = Vexx::Action;
  const auto make = [](float height = 0) {
    Try t(Flat(), {0, height, 0});
    const std::pair<Clip, float> kLengths[] = {
        {Clip::Slash1, 0.78f}, {Clip::Slash2, 0.84f}, {Clip::Slash3, 1.39f}, {Clip::Charge, 0.31f}, {Clip::Smash, 1}, {Clip::ChargedSmash, 1},
        {Clip::Launch, 1.1f}, {Clip::Uppercut, 0.667f}, {Clip::FlareKick, 0.533f}, {Clip::GroundBlast, 0.867f}, {Clip::CancelJump, 0.333f}};
    for (const auto& [clip, length] : kLengths)
      t.settings.Get(clip).length = length;
    return t;
  };
  const VexxControls press{0, 0, false, false, false, true, true}, hold{0, 0, false, false, false, false, true};
  const auto tap = [&](Try& t, VexxControls controls = {}) {
    controls.attack = controls.attackHeld = true;
    t.Run(Vexx::kStep, controls);
  };
  // Stabs: he has struck an enemy with the first slash, and the player goes on pressing.
  const auto stab = [&](float ahead, int presses) {
    Try one = make();
    for (const Clip clip : {Clip::StabLeft, Clip::StabRight})
      one.settings.Get(clip).length = 0.3f;
    one.settings.Get(Clip::LastStab).length = 1.2f;
    tap(one);
    one.Run(0.1f, kStand);
    tap(one);
    one.vexx.HasStruck(one.vexx.position + one.vexx.Forward() * ahead);
    one.Run(0.07f, kStand);
    int most = one.vexx.Stabs();
    for (int i = 0; i < presses; ++i) {
      tap(one);
      one.Run(0.1f, kStand);
      most = std::max(most, one.vexx.Stabs());
    }
    return std::pair(one, most);
  };
  CHECK(stab(1, 0).first.vexx.action == Action::Stab && stab(1, 0).first.vexx.CurrentClip(make().settings) == Clip::StabLeft);
  CHECK(stab(2, 0).first.vexx.action == Action::Slash2 && stab(-1, 0).first.vexx.action == Action::Slash2);
  auto [longer, stabs] = stab(1, 10);
  CHECK(stabs >= 3 && stabs <= 5 && longer.vexx.action == Action::Stab);
  longer.Run(0.7f, kStand);
  CHECK(longer.vexx.action == Action::LastStab);
  longer.Run(1.3f, kStand);
  CHECK(longer.vexx.action == Action::Idle);
  CHECK(stab(1, 60).second == 12); // not more, however long he presses
  // Each stab after the first throws him forward at 15 m/s, which is gone evenly within a tenth of a second: 0.625 for each.
  {
    const float start = make().vexx.position[0];
    auto [far, count] = stab(1, 10);
    far.Run(0.5f, kStand, [&] { count = std::max(count, far.vexx.Stabs()); });
    const float each = (far.vexx.position[0] - start) / static_cast<float>(count - 1);
    CHECK(count >= 3 && each > 0.55f && each < 0.8f);
  }
  // As stone he has no attack but the dive, after a long fall.
  {
    Builder level;
    level.Floor(-100, 100, -100, 100, 0, 0);
    Try stone(level.Build(), {0, 300, 0});
    stone.vexx.power = Vexx::Power::Stone;
    stone.Run(1, kStand);
    stone.Run(Vexx::kStep, {0, 0, false, false, false, true, true});
    CHECK(stone.vexx.action == Action::Fall);
    stone.Run(stone.settings.diveTime, kStand);
    stone.Run(Vexx::kStep, {0, 0, false, false, false, true, true});
    CHECK(stone.vexx.action == Action::Dive && !stone.vexx.onGround);
  }

  // His claws begin to burn: he stands still for it. Then he throws fire instead of slashing, also in the air.
  Try burning = make();
  for (const Clip clip : {Clip::Ignite, Clip::ThrowFire, Clip::ThrowFireInAir})
    burning.settings.Get(clip).length = 0.5f;
  CHECK(burning.vexx.Ignite() && !burning.vexx.Ignite());
  tap(burning);
  burning.Run(0.3f, kRun);
  CHECK(burning.vexx.action == Action::Ignite && burning.vexx.HorizontalSpeed() == 0);
  burning.Run(0.4f, kStand);
  CHECK(burning.vexx.action == Action::Idle);
  burning.vexx.SetBurning(true);
  tap(burning);
  CHECK(burning.vexx.action == Action::ThrowFire);
  burning.Run(0.6f, kStand);
  CHECK(burning.vexx.action == Action::Idle);
  burning.Run(0.2f, {0, 0, true, true});
  tap(burning);
  CHECK(burning.vexx.action == Action::ThrowFireInAir && !burning.vexx.onGround && burning.vexx.velocity[1] > 8);

  // The second slash turns to a creature that the first one has stunned, but not to one that is behind him.
  const auto yawAfter = [&](float aside) {
    Try one = make();
    tap(one);
    const float before = one.vexx.yaw;
    one.vexx.SetTargets({one.vexx.position + Vector{-std::sin(before + aside), 0, -std::cos(before + aside)} * 2});
    one.Run(0.2f, kStand);
    tap(one);
    return one.vexx.yaw - before;
  };
  CHECK(std::fabs(yawAfter(0.8f) - 0.8f) < 0.2f && yawAfter(2) == 0);

  // Three slashes. A press that comes too early waits. The first carries him a little forward.
  Try t = make();
  tap(t);
  CHECK(t.vexx.action == Action::Slash1 && t.vexx.CurrentClip(t.settings) == Clip::Slash1);
  tap(t);
  CHECK(t.vexx.action == Action::Slash1);
  t.Run(0.2f, kStand);
  CHECK(t.vexx.action == Action::Slash2);
  CHECK(t.vexx.position[0] > 0.1f && t.vexx.position[0] < 0.6f);
  t.Run(0.2f, kStand);
  tap(t);
  t.Run(0.1f, kStand);
  CHECK(t.vexx.action == Action::Slash3);
  t.Run(1.5f, kStand);
  CHECK(t.vexx.action == Action::Idle && t.vexx.onGround && Near(t.Feet(), 0));
  // Before an edge he slashes without moving.
  Builder plate;
  plate.Floor(-100, 1, -100, 100, 0, 0);
  Try near = make();
  near.world = plate.Build();
  near.vexx.position[0] = 0.8f;
  near.Run(0.1f, kStand);
  const float beforeEdge = near.vexx.position[0];
  for (int i = 0; i < 6; ++i) {
    tap(near);
    near.Run(0.3f, kStand);
  }
  CHECK(near.vexx.onGround && Near(near.vexx.position[0], beforeEdge, 0.01f));
  // The stick ends a slash early.
  tap(t);
  t.Run(0.5f, kRun);
  CHECK(t.vexx.action == Action::Slash1);
  t.Run(0.15f, kRun);
  CHECK(t.vexx.action == Action::Move);
  // A late third one is a smash; it is strong after one second.
  for (const float time : {0.1f, 0.5f, 1.2f, 3.0f}) {
    Try c = make();
    tap(c);
    c.Run(0.2f, kStand);
    tap(c);
    CHECK(c.vexx.action == Action::Slash2);
    c.Run(0.5f, kStand);
    c.Run(Vexx::kStep, press);
    CHECK(c.vexx.action == Action::Charge);
    bool wasStrong = false, wasWeak = false;
    const auto look = [&] {
      wasStrong = wasStrong || c.vexx.action == Action::ChargedSmash;
      wasWeak = wasWeak || c.vexx.action == Action::Smash;
    };
    c.Run(0.31f + time, hold, look);
    c.Run(0.5f, kStand, look);
    CHECK(wasStrong == (time > 1) && wasWeak == (time < 1));
  }
  // Uppercut, and a jump out of it
  for (const bool cancels : {false, true}) {
    Try u = make();
    u.Run(0.2f, {0, 0, false, false, true});
    tap(u, {0, 0, false, false, true});
    CHECK(u.vexx.action == Action::Uppercut);
    u.Run(0.55f, kStand);
    CHECK(u.vexx.action == Action::Uppercut && !u.vexx.onGround);
    u.Run(Vexx::kStep, {0, 0, cancels, false});
    CHECK((u.vexx.action == Action::CancelJump) == cancels);
    u.Run(2, kStand);
    CHECK(u.vexx.onGround && u.vexx.action == Action::Idle && (cancels ? u.highest > 4 : Near(u.highest, 3.75f, 0.1f)));
  }
  // The kick goes up, once in each jump.
  t = make();
  t.Run(0.3f, {0, 0, true, true});
  tap(t);
  CHECK(t.vexx.action == Action::FlareKick && t.vexx.velocity[1] > 15);
  t.Run(0.6f, kStand);
  CHECK(t.vexx.action == Action::Fall);
  tap(t);
  CHECK(t.vexx.action == Action::Fall);
  t.Run(2, kStand);
  CHECK(t.vexx.action == Action::Idle && t.vexx.onGround);
  // When an attack in the air ends, he cannot jump again.
  for (const Action attack : {Action::FlareKick, Action::Uppercut, Action::GroundBlast, Action::CancelJump}) {
    Try one = make(3);
    if (attack == Action::Uppercut || attack == Action::CancelJump) {
      one = make();
      one.Run(0.2f, {0, 0, false, false, true});
      tap(one, {0, 0, false, false, true});
      if (attack == Action::CancelJump) {
        one.Run(0.55f, kStand);
        one.Run(Vexx::kStep, {0, 0, true, false});
      }
    } else {
      one.Run(0.2f, kStand);
      if (attack == Action::FlareKick)
        tap(one);
      else
        one.Run(Vexx::kStep, {0, 0, false, false, true});
    }
    CHECK(one.vexx.action == attack);
    for (int i = 0; i < 200 && one.vexx.action == attack; ++i)
      one.Run(Vexx::kStep, kStand);
    CHECK(one.vexx.action == Action::Fall && !one.vexx.onGround);
    one.Run(Vexx::kStep, {0, 0, true, true});
    CHECK(one.vexx.action == Action::Fall);
  }
  // The ground blast holds him in the air for a moment, in which he only sinks a little.
  t = make();
  t.Run(0.35f, {0, 1, true, true});
  t.Run(Vexx::kStep, {0, 1, false, true, true});
  CHECK(t.vexx.action == Action::GroundBlast);
  const float height = t.Feet();
  t.Run(0.25f, {0, 1, false, true, true});
  CHECK(t.vexx.action == Action::GroundBlast && t.Feet() < height - 0.1f && t.Feet() > height - 0.25f && t.vexx.HorizontalSpeed() < 0.1f);
  // Then he shoots down, which pushes him up, and falls only after that.
  t.Run(0.29f, kStand);
  const float atShot = t.Feet();
  CHECK(t.vexx.velocity[1] <= 8 && t.vexx.velocity[1] > 6 && atShot < height && atShot > height - 0.8f);
  t.Run(0.2f, kStand);
  CHECK(!t.vexx.onGround && t.Feet() > atShot + 0.8f && t.Feet() > height);
  t.Run(2, kStand);
  CHECK(t.vexx.onGround && t.vexx.action == Action::Idle);
  // If the ground vanishes, a slash ends and he falls.
  Builder level;
  level.Floor(-10, 0.05f, -10, 10, 0, 0);
  level.Floor(-100, 100, -100, 100, -8, -8);
  Try edge(level.Build(), {0, 0, 0});
  edge.settings.Get(Clip::Slash1).length = 0.78f;
  tap(edge);
  edge.Run(0.2f, kStand);
  CHECK(edge.vexx.onGround && edge.vexx.action == Action::Slash1);
  edge.world.SetSolid(0, false);
  edge.Run(0.3f, kStand);
  CHECK(!edge.vexx.onGround && edge.vexx.action == Action::Fall);
  // After a long fall he dives, and sticks in the ground.
  t = make(90);
  t.Run(2.3f, kStand);
  tap(t);
  CHECK(t.vexx.action == Action::Dive);
  t.settings.Get(Clip::DiveLand).length = 2;
  for (int i = 0; i < 300 && t.vexx.action == Action::Dive; ++i)
    t.Run(Vexx::kStep, kStand);
  CHECK(t.vexx.action == Action::DiveLand);
  t.Run(2.1f, kStand);
  CHECK(t.vexx.action == Vexx::Action::Idle);
}

// He jumps off a wall that he climbs. The player can bring him back to it, holds the button too long, or the wall moves.
static void TestBackToClimb() {
  using Action = Vexx::Action;
  const auto hang = [] {
    Try t = AtWall();
    JumpAt(t);
    t.Run(2, kStand);
    t.Run(1, kRun);
    t.Run(0.5f, kStand);
    CHECK(t.vexx.action == Action::ClimbIdle);
    return t;
  };
  Try t = hang();
  const float height = t.vexx.position[1];
  t.Run(0.2f, {0, 0, true, true});
  CHECK(t.vexx.action == Action::WallJump && t.vexx.position[0] < -0.8f);
  float farthest = 0;
  for (int i = 0; i < 90 && t.vexx.action != Action::ClimbCatch; ++i) {
    t.Run(Vexx::kStep, kRun);
    farthest = std::min(farthest, t.vexx.position[0]);
  }
  CHECK(t.vexx.action == Action::ClimbCatch && farthest < -1 && t.vexx.position[1] > height - 1.5f);
  // Without the stick he goes away, as in the original.
  Try leaves = hang();
  leaves.Run(0.5f, {0, 0, true, true});
  CHECK(leaves.vexx.action != Action::ClimbCatch && leaves.vexx.position[0] < -2);
  // The button is held all the time: he takes hold at the top of the leap.
  Try holds = hang();
  bool caught = false;
  holds.Run(0.02f, {0, 1, true, true});
  holds.Run(1.5f, {0, 1, false, true}, [&] { caught = caught || holds.vexx.action == Action::ClimbCatch; });
  CHECK(caught);
  // If the wall moves away while he is in the air, he keeps its speed.
  Try drifts = hang();
  drifts.vexx.carriedSpeed = {0, 0, 2};
  const float side = drifts.vexx.position[2];
  drifts.Run(0.2f, {0, 0, true, true});
  drifts.Run(0.3f, kRun);
  CHECK(Near(drifts.vexx.position[2] - side, 1, 0.1f));
  // What he holds on to moves, and he and his hands with it.
  Try moves = hang();
  CHECK(moves.vexx.HeldObject().has_value() && !Try(Flat(), {0, 0, 0}).vexx.HeldObject());
  const auto before = *moves.vexx.Holds();
  const Matrix change = {{{1, 0, 0, 2}, {0, 1, 0, 3}, {0, 0, 1, 4}}};
  moves.vexx.CarryHands(change);
  const auto after = *moves.vexx.Holds();
  for (std::size_t i = 0; i < 2; ++i)
    CHECK(Near(Length(after[i].place - before[i].place - Vector{2, 3, 4}), 0));
}

// The camera goes behind him when he climbs, and stays away from him.
static void TestCameraAtClimb() {
  const Try t = AtWall();
  Play play(t.vexx.position + Vector{0.5f, 3, 0}, kCamera, -100);
  const auto run = [&](int steps, float forward, float turn, const std::function<void()>& each = {}) {
    for (int i = 0; i < steps; ++i) {
      play.Update(t.settings, t.world, {0, forward, false, false}, {turn, 0, 0, 0}, Vexx::kStep);
      if (each)
        each();
    }
  };
  // Where he is in the picture's direction: how far beside the straight way to the wall, and how far below him the camera is
  const auto eye = [&] {
    const Matrix view = play.View();
    Vector place{};
    for (std::size_t i = 0; i < 3; ++i)
      for (std::size_t j = 0; j < 3; ++j)
        place[i] -= view[j][i] * view[j][3];
    return place - play.Get().position;
  };
  const auto beside = [&] { return std::fabs(std::remainder(std::atan2(eye()[0], eye()[2]) - play.Get().yaw, 6.2831853f)); };
  run(20, 1, 0);
  run(90, 0, 0);
  CHECK(play.Get().IsClimbing());
  run(30, 0, 1);
  CHECK(beside() > 0.8f); // the player may look from the side
  run(60, 0, 0);
  CHECK(beside() > 0.8f);
  run(150, 0, 0);
  CHECK(beside() < 0.4f);
  run(150, 1, 0, [&] { CHECK(Length(eye()) > 3 && eye()[1] > -0.5f); });
  CHECK(play.Get().action == Vexx::Action::ClimbUp);
  // Also while he jumps off, so that forward still means back to the wall
  play.Update(t.settings, t.world, {0, 0, true, true}, {}, Vexx::kStep);
  for (int i = 0; i < 12; ++i)
    run(1, 0, 0);
  CHECK(play.Get().action == Vexx::Action::WallJump && std::fabs(eye()[2]) < 1);
  bool isBack = false;
  run(60, 1, 0, [&] { isBack = isBack || play.Get().action == Vexx::Action::ClimbCatch; });
  CHECK(isBack);
}

// The camera stays away from him while he pulls himself up a ledge.
static void TestCameraAtLedge() {
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(0, 10, -3, 3, 0, 4.7f);
  level.Box(0, 10, -3, 3, 4.7f, 5, CollisionMesh::Face::kLedge); // his head is below its lower side at first
  const Try t(level.Build(), {-10, 0, 0});
  auto settings = t.settings;
  settings.Get(Clip::PullUp).length = 1;
  Play play({-0.6f, 5.6f, 0}, kCamera, -100);
  const auto run = [&](int steps, bool jump) {
    float least = 100;
    for (int i = 0; i < steps; ++i) {
      play.Update(settings, t.world, {0, 0, jump && i == 0, false}, {}, Vexx::kStep);
      least = std::min(least, Length(Transform(play.View(), play.Get().position)));
    }
    return least;
  };
  run(120, false);
  CHECK(play.Get().action == Vexx::Action::LedgeHang);
  const float least = run(100, true);
  CHECK(play.Get().action == Vexx::Action::Idle && play.Get().position[1] > 5);
  if (least < 3)
    std::printf("the camera is only %.2f away\n", least);
  CHECK(least >= 3);
}

static void TestSettings() {
  const auto text = [](const char* name, const std::string& value) { return TextPart{name, value, {}, {}}; };
  TextPart variables{"actor_variables", "", {}, {}}, modes{"modes", "", {}, {}};
  for (const char* name :
       {"fgravity", "fmaxhvelocitysneak", "fmaxhvelocitywalk", "fmaxhvelocityjog", "fmaxhvelocityrun", "fmaxhvelocitywalkingcarryingactor", "fjumpcarryingactorinitialyvelocity", "fturnspeed",
        "facceleratetofullruntime", "fdeceleratefromfullruntime", "fjumpinitialyvelocity",
        "fdoublejumpinitialyvelocity", "flongjumpinitialzvelocity", "flongjumpinitialyvelocity",
        "fpulsejumpinitialyvelocity", "fsuppressgroundpoundtime", "fdoublejumptimethresholdtime", "fyvelocityscalejumpbuttreleased",
        "fupwardspeedtostartslowingtransition", "faircontrolacceleratetomaxtime",
        "ftimebeforepanicbegin", "ftimetoproducehardlanding", "ftimetoproducesplatlanding", "fslidingforcescale",
        "fslidingslopeforcescale", "fslidingautoturnrate", "fslidingturnspeed", "fcarvingscalea", "fcarvingscaleb",
        "fbrakingscale", "fmaxspeed", "fwallgrabtime", "fwalljumpinitialyvelocity", "fwalljumpinitialzvelocity",
        "fturnratewhilejumping", "fwalljumpminvelocitytoexecute", "fwalljumpmaxyvelocity",
        "fwalljumpmaxallowedanglefromwallnormal", "fclimbleapupinitialyvelocity",
        "fclimbleapleftrightinitialxvelocity", "fclimbleapleftrightinitialyvelocity", "fpoleclimbleapinitialyvelocity",
        "fpoleclimbleapinitialzvelocity", "fpolesitleapinitialyvelocity", "fpolesitleapinitialzvelocity",
        "fslash1nocanceltime", "fslash2nocanceltime", "fslash3nocanceltime", "fslash2toregularslash3window", "fslash3altnocanceltime",
        "fpunch3altminchargetime", "fpunch3altmaxchargetime", "fmaxturnbetweenslashes", "fflarekickinitialyvelocity",
        "fmaxyveltocanceluppercut", "fcanceljumpinitialyvelocity", "fgroundblasthorzvelocityscale",
        "fmintimebeforeswandiveallowed", "mass", "drage", "fmaxwatersurfaceswimforce", "fsurfaceturnspeed", "fmaxunderwaterswimforce",
        "fmaxhvelocityunderwaterswim", "funderwaterturnrate", "funderwatermaxturnrate", "funderwaterturnmaxbank", "funderwaterpitchblend",
        "funderwatermaxpitchblend", "fshoreleapfinalvelocitypush", "fshoreleapfinalvelocitydeceleratetime", "hstime", "fshockedtime", "fmininitverticalspeed", "fmaxinitverticalspeed", "fmininithorizontalspeed", "fmaxinithorizontalspeed", "finhibitedtimescale", "fbreakvalue",
        "fbreakvaluetobeginshakemode", "fbreakincrease", "fbreakdecrease", "fbreakdecreasetimeout", "fflinchinitialzvelocity", "fflinchtimetodecelerate",
        "fstonegravityscale", "fstonemaxhvelocity", "fstoneacceleratetofullruntime", "fstonesideaircontattenuate", "fstonedensity",
        "fglidingmaximumforwardspeed", "fglidingforwardacceleration", "fglidingmaxpitch", "fglidingmaxturnrate", "fglidingmingroundclearance",
        "fpowerupmaxunderwaterswimforce", "fpowerupunderwaterturnrate", "fpowerupunderwatermaxturnrate", "fpowerupunderwaterpitchblend",
        "fpowerupunderwatermaxpitchblend", "fwaterburstleapinitialyvelocity", "fburstleapnohorzvelocitypitch", "fmintimebetweenidletwitches",
        "fmaxtimebetweenidletwitches", "fworldspecifictwitchpercentchance", "ffurybuttontimeout", "ffurypunchendholdtime", "fwallknockbackinitialzvelocity", "fwallknockbacktimetodecelerate", "fwallfacingangle", "fminvelocity", "fminspeed"})
    variables.parts.push_back({name, "", {7}, {}});
  variables.parts.push_back({"fglidingminfallspeed", "", {-7}, {}});
  variables.parts.push_back({"fminfallvelocitytotriggerdamage", "", {-7}, {}});
  for (const char* name : {"breakout_lean_left", "breakout_lean_right", "beast_get_on", "beast_idle", "beast_bumpback", "IDLE", "SNEAK", "WALK", "JOG", "RUN", "skid_to_stop", "JUMP", "double_jump", "dummy_jump_slowing",
                           "fall", "fall_panicked", "land_light", "land_hard", "land_splat", "CROUCH", "CROUCHED_SKID", "LONG_JUMP", "PULSE_JUMP", "wall_grab", "WALL_JUMP", "catch_to_shimmy", "LEDGE_HANG", "ledge_shimmy_left",
                           "ledge_shimmy_right", "LEDGE_PULLUP", "SLOPE_SLIDE", "climb", "climb_idle", "climb_left", "climb_right", "climb_down",
                           "dummy_climb_leap_up_anticipation", "dummy_climb_leap_up_fall", "dummy_climb_leap_up_catch",
                           "dummy_climb_leap_left_anticipation", "dummy_climb_leap_left_fall", "dummy_climb_leap_left_catch",
                           "dummy_climb_leap_right_anticipation", "dummy_climb_leap_right_fall", "dummy_climb_leap_right_catch",
                           "monkeybar_forward", "monkeybar_idle_left", "monkeybar_idle_right", "pole_idle_left", "pole_idle_right",
                           "pole_climb", "pole_climb_down_left", "pole_climb_down_right", "pole_climb_onto", "pole_land_on_top",
                           "POLE_SIT", "PUNCH1", "PUNCH2", "PUNCH3", "punch3_alt_charge", "punch3_alt_charge_hold", "punch3_alt",
                           "punch3_alt_full_charge", "uppercut_alt", "UPPERCUT", "FLARE_KICK", "ground_blast", "CANCEL_JUMP",
                           "swan_dive", "land_dive", "surface_idle", "surface_swim", "underwater_idle", "underwater_swim", "dummy_swim_up",
                           "dummy_swim_down", "leap_from_water_to_shore", "death_underwater_drowning", "FLINCH", "flinch_backwards", "KNOCKED_BACK",
                           "KNOCKED_BACK_LAND", "knocked_back_getup", "DANGLE_IDLE", "sumo_picked_up", "sumo_punched", "SHOCKED", "INHIBITOR_SHAKE", "inhibitor_break", "on_fire", "fake_run", "open_doors", "gate_blast_start", "powerup_finale", "cinema_crouch", "sundial_idle", "sundial_turn_right", "sundial_turn_left", "fury_stab_left", "fury_stab_right", "fury_end", "fireball_ground", "fireball_air", "ignite_gauntlets", "get_glide_powerup", "get_stone_powerup", "get_swim_powerup", "water_burst_leap", "stone_run", "glide", "glide_dive", "glide_brake", "death", "death_squashed_or_crushed", "death_lava", "death_quicksand", "falling_dead", "landed_dead", "wall_knockback", "dummy_slope_lean_left", "dummy_slope_lean_right", "turn_knee_up", "turn_lower_knee", "turn_to_run_left", "turn_to_run_right", "wall_sneak_idle", "wall_sneak_move_left", "wall_sneak_move_right", "wall_sneak_peek_left", "wall_sneak_peek_right", "first_person", "fp_turn_left", "push", "lift_object", "idle_carrying_object", "walk_carrying_object", "jump_carrying_object", "fall_carrying_object", "throw_object", "throw_object_air", "activate_shaman"})
    modes.parts.push_back({"mode", name, {}, {{"anim", "", {}, {text("anim_file", std::string("Y:\\Data\\") + name + ".anm")}}}});
  // These have several animations.
  for (const char* name : {"idle_twitch", "idle_twitch_world1", "idle_twitch_world3"}) {
    TextPart mode{"mode", name, {}, {{"prop", "", {}, {}}}};
    for (int i = 0; i < 5; ++i)
      mode.parts.push_back({"anim", "", {}, {text("anim_file", std::string("Y:\\Data\\") + name + std::to_string(i) + ".anm")}});
    modes.parts.push_back(std::move(mode));
  }
  // Sounds at two moments of an animation. Only the event 1 plays them.
  const auto sound = [&](double time, const char* file, double kind, double flags) {
    const TextPart event{"event", "Play sound", {}, {{"a", "", {kind}, {}}, text("soundfile", file), {"sc", "", {2}, {}},
                                                     {"f", "", {flags}, {}}, {"vt", "", {1}, {}}, {"vv", "", {0.5}, {}}}};
    return TextPart{"link", "", {}, {{"cause", "Time", {}, {{"time", "", {time}, {}}}}, {"events", "", {}, {event}}}};
  };
  const TextPart links{"links", "$/\\Data\\Run.anm", {},
                       {sound(0.5, "S=84,V=0,0", 1, 12), sound(0.25, "S=83", 1, 8), sound(0, "S=9", 2, 0), sound(0, "", 1, 0), sound(0, "S=x", 1, 0)}};
  const TextPart actor{"actor", "", {}, {text("actor_mesh", "$/\\Data\\Vexx.atf"), variables, modes, {"link_lists", "", {}, {links}}}};
  std::string error;
  const auto read = VexxSettings::Read({actor}, error);
  CHECK(read && read->jumpSpeed == 7 && read->gravity == 7 && read->Get(Clip::Slide).file == "data\\slope_slide.anm");
  CHECK(read && read->model.ends_with("data\\vexx.atf"));
  // A level can say some of it itself. What makes no sense there does not count.
  const TextPart own{"actor_variables", "", {}, {{"fmaxspeed", "", {30}, {}}, {"fgravity", "", {0}, {}}}};
  const auto faster = VexxSettings::Read({actor}, error, false, &own);
  CHECK(read && faster && faster->slideMostSpeed == 30 && faster->gravity == 7 && read->slideMostSpeed == 7);
  CHECK(read && read->Get(Clip::Startle).file == "data\\idle_twitch2.anm" && read->Get(Clip::Scout).file == "data\\idle_twitch_world30.anm");
  const auto& sounds = read ? read->Get(Clip::Run).sounds : std::vector<VexxSound>{};
  CHECK(sounds.size() == 2 && read->Get(Clip::Walk).sounds.empty());
  if (sounds.size() == 2) {
    CHECK(sounds[0].number == 83 && sounds[0].time == 0.25f && !sounds[0].onGround);
    CHECK(sounds[1].number == 84 && sounds[1].slot == 2 && sounds[1].onGround && sounds[1].volume == 0.5f);
  }
  // The shadows of the small games have other sounds for the same animations, and these say themselves what the ground is.
  if (auto shadow = read) {
    const TextPart others{"links", "Y:\\Data\\Run.anm", {}, {sound(0.5, "S=6138,V=0,2,V=1,1", 1, 0)}};
    shadow->Get(Clip::Walk).sounds = {{5, 0}};
    shadow->TakeSounds({{"actor", "", {}, {{"link_lists", "", {}, {others}}}}});
    const auto& steps = shadow->Get(Clip::Run).sounds;
    CHECK(shadow->Get(Clip::Walk).sounds.empty() && steps.size() == 1);
    CHECK(steps.size() == 1 && steps[0].number == 6138 && !steps[0].onGround && steps[0].ground == 2 && steps[0].groundModifier == 1);
    CHECK(sounds.size() == 2 && sounds[1].ground == 0 && sounds[1].groundModifier == 0); // 0 is any
    shadow->TakeSounds({});
    CHECK(shadow->Get(Clip::Run).sounds.empty());
  }
  // The moment and the speed of the recoil are in the links of the animation.
  const TextPart recoil{"event", "ChCh", {}, {{"tach", "", {19}, {}}, {"v", "", {9}, {}}}};
  auto shoots = actor;
  shoots.parts[3].parts.push_back({"links", "Y:\\Data\\Ground_Blast.anm", {},
                                   {{"link", "", {}, {{"cause", "Time", {}, {{"time", "", {0.5}, {}}}}, {"events", "", {}, {recoil}}}}}});
  const auto withRecoil = VexxSettings::Read({shoots}, error);
  CHECK(withRecoil && withRecoil->blastRecoil == 9 && withRecoil->blastShotTime == 0.5f && read && read->blastRecoil == 8);
  auto preview = actor;
  for (auto& mode : preview.parts[2].parts)
    if (mode.text == "gate_blast_start")
      mode.text = "put_heart_in_gate";
  CHECK(!VexxSettings::Read({preview}, error));
  for (auto& field : preview.parts[1].parts)
    if (field.name == "fslash3nocanceltime")
      field.numbers = {0};
  CHECK(!VexxSettings::Read({preview}, error, true));
  std::erase_if(preview.parts[1].parts, [](const TextPart& field) { return field.name == "fslash3nocanceltime"; });
  CHECK(!VexxSettings::Read({preview}, error));
  const auto early = VexxSettings::Read({preview}, error, true);
  CHECK(early && early->slash3Time == VexxSettings{}.slash3Time && early->Get(Clip::GateBlast).file == "data\\gate_blast_start.anm");
  auto bad = actor;
  bad.parts[1].parts[3].numbers = {0};
  CHECK(!VexxSettings::Read({bad}, error) && error.find("fmaxhvelocityjog") != std::string::npos);
  bad = actor;
  bad.parts[2].parts.pop_back();
  CHECK(!VexxSettings::Read({bad}, error));
  CHECK(!VexxSettings::Read({}, error));
}

// A platform takes him along: 3 up, and a quarter turn around the middle of the level
static void TestCarry() {
  Play play({2, 5, 0}, 0.5f, -100);
  const Matrix before = play.View();
  play.Carry(PlaceObject({0, 3, 0}, {0, 90, 0}, {1, 1, 1}));
  // The camera goes with him, so that a point which moved as far is where it was in the picture.
  for (const Vector& point : {Vector{0, 0, 0}, Vector{4, 5, 6}})
    CHECK(Length(Transform(before, point) - Transform(play.View(), point + Vector{-2, 3, -2})) < 0.001f);
  const Vexx& vexx = play.Get();
  const Matrix place = play.Place();
  CHECK(std::fabs(vexx.position[0]) < 0.001f && std::fabs(vexx.position[1] - 8) < 0.001f && std::fabs(vexx.position[2] + 2) < 0.001f);
  CHECK(std::fabs(vexx.yaw - 0.5f - 1.5707963f) < 0.001f);
  CHECK(std::fabs(place[1][3] - (8 - Vexx::kSole)) < 0.001f && std::fabs(place[2][3] + 2) < 0.001f); // without a jump in between

  // Pitch/roll transforms Vexx's body center around the pivot, not his feet (CActor::Turn, e.g. Monkey_Flip).
  Play flipped({2, 5, 0}, 0, -100);
  const Matrix pivot = PlaceObject({0, 5, 0}, {}, {1, 1, 1}), invPivot = PlaceObject({0, -5, 0}, {}, {1, 1, 1});
  flipped.Carry(Multiply(pivot, Multiply(PlaceObject({}, {0, 0, 180}, {1, 1, 1}), invPivot)));
  CHECK(Near(flipped.Get().position[0], -2) && Near(flipped.Get().position[1], 5) && Near(flipped.Get().position[2], 0));

  // What carries him does not take him through a wall: he stays in front of it and goes on along it, as a passenger of the original.
  Builder ground, wall;
  ground.Floor(-10, 10, -10, 10, 0, 0);
  wall.Box(5, 6, -10, 10, -5, 20);
  SolidWorld world = ground.Build(); // object 0 carries him
  wall.Build();
  world.Place(world.AddMesh(wall.mesh), kNoChange);
  const auto carried = [&](const Vector& way, bool withWorld) {
    Play one({2, Vexx::kSole, 0}, 0, -100);
    one.Carry(PlaceObject(way, {}, {1, 1, 1}), withWorld ? &world : nullptr, 0);
    return one.Get().position;
  };
  CHECK(Near(carried({5, 0, 0}, false)[0], 7)); // as before, where nothing is known of the level
  const Vector stopped = carried({5, 2, 1}, true);
  CHECK(stopped[0] > 4.6f && stopped[0] < 4.71f && Near(stopped[1], Vexx::kSole + 2) && Near(stopped[2], 1));
  CHECK(Near(carried({1, 3, -2}, true)[0], 3) && Near(carried({-4, 0, 0}, true)[0], -2)); // free, and away from it
}

// Link mode changes ("idle", "fall", "shocked") and steep flipping platforms (>45 degrees).
static void TestLinkModesAndFlip() {
  using Action = Vexx::Action;
  // Change mode "idle" releases Vexx from monkey bars (Monkey_Flip flip_under).
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(-1, 5, -0.8f, 0.8f, 3, 3.2f, 0, 0, CollisionMesh::Face::kMonkeyBar);
  Try t = AtWall();
  t.world = level.Build();
  Play play({0, kSole + 0.01f, 0}, kCamera, -100);
  for (int i = 0; i < 6; ++i)
    play.Update(t.settings, t.world, kStand, {}, Vexx::kStep);
  play.Update(t.settings, t.world, {0, 0, true, true}, {}, Vexx::kStep);
  for (int i = 0; i < 48; ++i)
    play.Update(t.settings, t.world, {0, 0, false, true}, {}, Vexx::kStep);
  CHECK(play.Get().action == Action::BarHangLeft);
  play.Idle();
  CHECK(play.Get().action == Action::Fall && !play.Get().onGround);
  for (int i = 0; i < 90; ++i)
    play.Update(t.settings, t.world, kStand, {}, Vexx::kStep);
  CHECK(play.Get().onGround && play.Get().action == Action::Idle);

  // "shocked" -> "idle" -> "fall"
  play.Shock();
  CHECK(play.Get().action == Action::Shocked);
  play.Idle();
  CHECK(play.Get().action == Action::Idle && play.Get().onGround);
  play.Fall();
  CHECK(play.Get().action == Action::Fall && !play.Get().onGround);

  // A platform tilted past 45 degrees drops Vexx off instead of keeping onGround true.
  Builder steep;
  steep.Floor(-100, 100, -100, 100, -10, -10);
  // 60-degree ramp in X: slope dy/dx = tan(60 deg) = 1.732, normal.y = 0.5 < kWalkable (0.707)
  const float rise = std::tan(60.0f * kPi / 180.0f);
  steep.Floor(-2, 2, -2, 2, -2 * rise, 2 * rise);
  Try onSteep(steep.Build(), {0, 0, 0});
  onSteep.vexx.position = {0, kSole, 0};
  onSteep.vexx.onGround = true;
  onSteep.vexx.action = Action::Idle;
  onSteep.Run(Vexx::kStep, kStand);
  CHECK(!onSteep.vexx.onGround || onSteep.vexx.action == Action::Slide);
}

// Links forbid him to jump, and allow it again.
static void TestAllow() {
  const SolidWorld world = Flat();
  const VexxSettings settings;
  Play play({0, Vexx::kSole, 0}, 0, -100);
  for (int i = 0; i < 30; ++i) // he lands
    play.Update(settings, world, {}, {}, Vexx::kStep);
  const auto jumps = [&] {
    play.Update(settings, world, {0, 0, true, true}, {}, Vexx::kStep);
    const bool out = !play.Get().onGround || play.Get().action == Vexx::Action::Jump;
    for (int i = 0; i < 180; ++i)
      play.Update(settings, world, {}, {}, Vexx::kStep);
    return out;
  };
  CHECK(jumps());
  play.Allow(0, 2);
  CHECK(!jumps() && play.May(Play::Deed::Attack));
  play.Allow(2, 0);
  CHECK(jumps());
  play.Allow(4, 1); // everything but attacks
  CHECK(!jumps() && play.May(Play::Deed::Attack) && !play.May(Play::Deed::Crouch));
  play.Allow(1, 0); // everything
  CHECK(jumps() && play.May(Play::Deed::Crouch));
  play.Allow(0, 2);
  play.Restart();
  CHECK(play.May(Play::Deed::Jump));
}

// While a scene has the camera, the stick goes by what the player sees, not by the camera behind him.
static void TestSceneCamera() {
  const SolidWorld world = Flat();
  const VexxSettings settings;
  for (const bool hasScene : {false, true}) {
    Play play({0, Vexx::kSole, 0}, 0, -100);
    for (int i = 0; i < 60; ++i) {
      if (hasScene)
        play.SetSceneYaw(kCamera); // towards larger x
      play.Update(settings, world, {0, 1, false, false}, {}, Vexx::kStep);
    }
    const Vector& place = play.Get().position;
    CHECK(hasScene ? place[0] > 2 && std::fabs(place[2]) < 1 : place[2] < -2 && std::fabs(place[0]) < 0.1f);
  }
}

// Something holds him: he is slow until he has turned the stick often enough.
// A Sliph has him in its mouth.
static void TestHanging() {
  Try t = AtWall();
  Vexx& vexx = t.vexx;
  const Vector place = vexx.position;
  for (int i = 0; i < 60; ++i) {
    const Vector mouth = place + Vector{0, 1 + 0.01f * static_cast<float>(i), 3};
    vexx.HangAt(mouth);
    vexx.Step(t.settings, t.world, {}, 0);
    CHECK(vexx.action == Vexx::Action::Dangle && std::fabs(vexx.position[1] - mouth[1]) < 0.01f);
  }
  for (int i = 0; i < 180; ++i)
    vexx.Step(t.settings, t.world, {}, 0);
  CHECK(vexx.action != Vexx::Action::Dangle && vexx.position[1] < place[1] + 0.5f);
}

// While the first Sumo pulls him, and after a tackle, only the buttons do nothing.
static void TestStoppedButtons() {
  const Try t = AtWall();
  Play play(t.vexx.position, 0, -100);
  const auto run = [&](int steps, const VexxControls& controls) {
    for (int i = 0; i < steps; ++i)
      play.Update(t.settings, t.world, controls, {}, Vexx::kStep);
  };
  const VexxControls nothing, jump{.jump = true}, attack{.attack = true}, crouch{.crouchHeld = true};
  run(30, nothing);
  play.StopButtons(true);
  run(30, {.right = -1, .jump = true, .crouchHeld = true, .attack = true});
  CHECK(play.Get().action == Vexx::Action::Move && Length(play.Get().position - t.vexx.position) > 0.5f);
  CHECK(play.May(Play::Deed::Jump)); // the screen shows the buttons as usual
  run(60, nothing);

  // A button waits for a moment, and not longer.
  run(1, attack), run(1, jump), run(30, nothing);
  play.StopButtons(false);
  run(5, nothing);
  CHECK(play.Get().action == Vexx::Action::Idle);
  play.StopButtons(true);
  run(1, jump), run(5, nothing);
  CHECK(play.Get().action == Vexx::Action::Idle);
  play.StopButtons(false);
  run(2, nothing);
  CHECK(play.Get().action == Vexx::Action::Jump);
  run(120, nothing);

  // Crouch has to be pressed again, but he stays crouched if he was before.
  play.StopButtons(true);
  run(40, crouch);
  play.StopButtons(false);
  run(10, crouch);
  CHECK(play.Get().action == Vexx::Action::Idle);
  run(5, nothing), run(10, crouch);
  CHECK(play.Get().action == Vexx::Action::Crouch);
  play.StopButtons(true);
  run(10, crouch);
  CHECK(play.Get().action == Vexx::Action::Crouch);
}

static void TestHeld() {
  const Try t = AtWall();
  auto settings = t.settings;
  settings.Get(Clip::BreakFree).length = 0.5f;
  Play play(t.vexx.position, 0, -100);
  const auto run = [&](int steps, float right) {
    bool isFree = false;
    for (int i = 0; i < steps; ++i) {
      play.Update(settings, t.world, {right, 0, false, false}, {}, Vexx::kStep);
      isFree = isFree || play.BreaksFree();
    }
    return isFree;
  };
  run(30, 0);
  CHECK(play.TimeScale() == 1 && !play.HeldPart(settings));
  play.Hold(true);
  CHECK(play.HeldPart(settings) == 1.0f); // his links show it
  CHECK(!run(6, 1) && play.TimeScale() == settings.heldTime);
  int turns = 0;
  for (bool isFree = false; !isFree && turns < 30; ++turns) {
    isFree = run(6, turns % 2 == 0 ? -1.0f : 1.0f);
    CHECK(turns != 6 || play.Get().action == Vexx::Action::Struggle);
  }
  CHECK(turns == static_cast<int>(settings.breakValue) + 1);
  CHECK(play.Get().action == Vexx::Action::BreakFree);
  play.Hold(false);
  run(60, 0);
  CHECK(play.Get().action == Vexx::Action::Idle);

  // Too slowly: he loses it again, and does not even struggle.
  play.Hold(true);
  bool isFree = false;
  for (int i = 0; i < 30; ++i)
    isFree = run(70, i % 2 == 0 ? -1.0f : 1.0f) || isFree;
  CHECK(!isFree && play.Get().action != Vexx::Action::Struggle);

  // In the hands of the first Sumo he is as fast as always, and jumps when he is free.
  play.Hold(false);
  run(60, 0);
  play.HoldInHands(true);
  play.Stop(true); // the stick does nothing else
  const Vector held = play.Get().position;
  CHECK(!run(6, 1) && play.TimeScale() == 1 && std::fabs(play.Get().position[0] - held[0]) < 0.01f);
  isFree = false;
  for (int i = 0; i < 30 && !isFree; ++i)
    isFree = run(6, i % 2 == 0 ? -1.0f : 1.0f);
  CHECK(isFree && play.Get().velocity[1] > 0);
  play.HoldInHands(false);
  play.Stop(false);
  run(120, 0);
  const Vector goal = play.Get().position + Vector{0, 1, 0};
  play.HangAt(goal, Vexx::Grip::PickedUp);
  CHECK(play.Get().action == Vexx::Action::PickedUp);
  play.HangAt(goal, Vexx::Grip::Punched);
  CHECK(play.Get().action == Vexx::Action::Punched && play.Get().position == goal);
  run(120, 0);
  CHECK(play.Get().action != Vexx::Action::PickedUp && play.Get().action != Vexx::Action::Punched);

  // During that fight nothing hurts him.
  play.Guard(true);
  CHECK(!play.Get().CanBeHurt() && !play.Harm(settings, {}, 1, HarmKind::Fall, [] { return 0.5f; }));
  play.Kill(settings);
  CHECK(play.Get().health > 0);
  play.Guard(false);
  {
    Play other(t.vexx.position, 0, -100);
    other.Kill(settings);
    CHECK(other.Get().IsDying() && other.Get().health == 0);
  }

  // Ice around him: he does nothing at all until it bursts.
  play.Hold(false);
  run(60, 0);
  const Vector before = play.Get().position;
  play.Freeze(true);
  run(60, -1);
  CHECK(play.TimeScale() == 0 && play.Get().position == before);
  play.Freeze(false);
  run(30, -1);
  CHECK(play.TimeScale() == 1 && play.Get().position != before);
}

// Wind and currents
static void TestPushes() {
  RegionPush wind;
  wind.movement = {2, 0, 0};
  Try drift(Flat(), {});
  drift.Run(1, kStand, [&] { drift.vexx.SetPush(wind); });
  CHECK(drift.vexx.onGround && Near(drift.vexx.position[0], 2, 0.1f) && Near(Length(drift.vexx.velocity), 0));

  // The drag of a region that is no water slows him: he falls more slowly through it (the tube of the piano).
  {
    RegionPush thick;
    thick.drag = 2;
    Try free(Flat(), {0, 60, 0}), slowed(Flat(), {0, 60, 0});
    free.Run(1, kStand);
    slowed.Run(1, kStand, [&] { slowed.vexx.SetPush(thick); });
    CHECK(!free.vexx.onGround && !slowed.vexx.onGround && slowed.vexx.velocity[1] < 0 && slowed.vexx.velocity[1] > 0.7f * free.vexx.velocity[1]);
    CHECK(slowed.vexx.position[1] > free.vexx.position[1] + 0.5f);
  }

  RegionPush weak;
  weak.force = {0, 300, 0}; // less than his weight
  Try stays(Flat(), {});
  stays.Run(1, kStand, [&] { stays.vexx.SetPush(weak); });
  CHECK(stays.vexx.onGround && Near(stays.Feet(), 0) && Near(stays.vexx.velocity[1], 0));

  RegionPush updraft;
  updraft.force = {0, 1500, 0};
  Try rises(Flat(), {});
  rises.Run(1, kStand, [&] { rises.vexx.SetPush(updraft); });
  CHECK(!rises.vexx.onGround && rises.Feet() > 10 && rises.vexx.velocity[1] > 20);
  rises.vexx.SetPush({});
  rises.Run(5, kStand);
  CHECK(rises.vexx.onGround && Near(rises.Feet(), 0));

  RegionPush vent;
  vent.speed = Vector{0, 25, 0};
  Try blown(Flat(), {});
  blown.Run(1, kStand, [&] { blown.vexx.SetPush(vent); });
  CHECK(Near(blown.Feet(), 24.5f, 1)); // always as fast, whatever he weighs

  // Between the wind and a wall he is not stuck.
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(5, 6, -100, 100, 0, 50);
  wind.movement = {10, 0, 0};
  Try wall(level.Build(), {});
  wall.Run(2, kStand, [&] { wall.vexx.SetPush(wind); });
  CHECK(wall.vexx.onGround && wall.vexx.position[0] > 3 && wall.vexx.position[0] < 5);
}

// He hangs from a bar by one hand, and can look around too. He turns with the view, and lets go only when the player wants it.
static void TestLookingFromBar() {
  using Action = Vexx::Action;
  Builder level;
  level.Floor(-100, 100, -100, 100, 0, 0);
  level.Box(-1, 5, -0.8f, 0.8f, 3, 3.2f, 0, 0, CollisionMesh::Face::kMonkeyBar);
  Try t = AtWall();
  t.world = level.Build();
  vexxed::Play play({0, kSole + 0.01f, 0}, kCamera, -100);
  const auto run = [&](float seconds, const VexxControls& controls) {
    for (int i = 0; i < std::lround(seconds * 60); ++i)
      play.Update(t.settings, t.world, controls, {}, Vexx::kStep);
  };
  run(0.1f, kStand);
  run(Vexx::kStep, {0, 0, true, true});
  run(1, {0, 0, false, true});
  CHECK(play.Get().action == Action::BarHangLeft);
  const Vector before = play.Get().position;
  const float yaw = play.Get().yaw;
  play.ToggleLook();
  CHECK(play.IsLooking());
  run(0.5f, {1, 0, false, false});
  CHECK(play.IsLooking() && play.Get().HangsStill() && Near(std::remainder(play.Get().yaw - yaw, 2 * kPi), -kPi / 4, 0.03f));
  CHECK(Near(play.Get().position[1], before[1], 0.05f));
  play.ToggleLook();
  run(0.1f, kStand);
  CHECK(!play.IsLooking() && play.Get().HangsStill());
}

// What the buttons on a touchscreen show must be what a press then does.
static void TestButtonHints() {
  using Action = Vexx::Action;
  Try t(Flat(), {0, 0, 0});
  t.Run(0.3f, kStand);
  auto hints = t.vexx.ButtonHints(t.settings);
  CHECK(hints.canFlick && !hints.isRunning && hints.jump == TouchIcon::Jump && hints.attack == TouchIcon::Slash && hints.crouch == TouchIcon::Crouch);
  CHECK(hints.flickJump == TouchIcon::HighJump && hints.flickAttack == TouchIcon::Uppercut && !hints.jumpFaded && !hints.attackFaded && !hints.crouchFaded);
  VexxControls crouch;
  crouch.crouchHeld = true;
  t.Run(0.1f, crouch);
  CHECK(t.vexx.ButtonHints(t.settings).canFlick && t.vexx.ButtonHints(t.settings).flickJump == TouchIcon::HighJump);
  crouch.jump = crouch.jumpHeld = true;
  t.Run(0.1f, crouch);
  CHECK(t.vexx.action == Action::HighJump);
  hints = t.vexx.ButtonHints(t.settings);
  CHECK(!hints.canFlick && hints.jumpFaded && hints.attack == TouchIcon::Kick && hints.attackFaded); // too early for a kick
  t.Run(0.2f, kStand);
  CHECK(!t.vexx.ButtonHints(t.settings).attackFaded);

  Try run(Flat(), {0, 0, 0});
  run.Run(1, kRun);
  hints = run.vexx.ButtonHints(run.settings);
  CHECK(hints.canFlick && hints.isRunning && hints.flickJump == TouchIcon::LongJump && hints.flickAttack == TouchIcon::DashUppercut);
  VexxControls slide = kRun;
  slide.crouchHeld = true;
  run.Run(0.05f, slide);
  CHECK(run.vexx.ButtonHints(run.settings).flickJump == TouchIcon::LongJump); // still, while he skids crouched
  slide.jump = true;
  run.Run(0.05f, slide);
  CHECK(run.vexx.action == Action::LongJump);

  Try air(Flat(), {0, 0, 0});
  air.Run(0.3f, kStand);
  VexxControls jump;
  jump.jump = jump.jumpHeld = true;
  air.Run(0.3f, jump);
  hints = air.vexx.ButtonHints(air.settings);
  CHECK(!air.vexx.onGround && !hints.canFlick && hints.attack == TouchIcon::Kick && !hints.attackFaded && hints.crouch == TouchIcon::GroundBlast && !hints.crouchFaded);
  VexxControls kick;
  kick.attack = true;
  air.Run(Vexx::kStep, kick);
  CHECK(air.vexx.action == Action::FlareKick && air.vexx.ButtonHints(air.settings).attackFaded); // once in each jump
  air.Run(2, kStand);
  CHECK(air.vexx.onGround && !air.vexx.ButtonHints(air.settings).attackFaded);

  air.vexx.SetBurning(true);
  CHECK(air.vexx.ButtonHints(air.settings).attack == TouchIcon::Fireball);
}

int main() {
  TestButtonHints();
  TestSitting();
  TestPushes();
  TestStoppedButtons();
  TestHeld();
  TestHanging();
  TestCarry();
  TestLinkModesAndFlip();
  TestSceneCamera();
  TestCameraAtLedge();
  TestBackToClimb();
  TestCameraAtClimb();
  TestGroundVanishes();
  TestAsInOriginal();
  TestFakeRun();
  TestPoses();
  TestAllow();
  TestRunning();
  TestOriginalLimits();
  TestMovementRules();
  TestClimbingRules();
  TestLinkModes();
  TestFriction();
  TestJumping();
  TestCrouching();
  TestTwitches();
  TestObstacles();
  TestShove();
  TestWalls();
  TestLedges();
  TestClimbing();
  TestTouchedTypes();
  TestBars();
  TestPoles();
  TestAttacks();
  TestJoints();
  TestSlopes();
  TestFalling();
  TestBumps();
  TestSneaking();
  TestCarrying();
  TestPushing();
  TestLooking();
  TestLookingFromBar();
  TestBouncing();
  TestDash();
  TestPlay();
  TestAnimator();
  TestSettings();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures == 0 ? 0 : 1;
}
