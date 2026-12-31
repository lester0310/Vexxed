// What links and enemies let the camera behind Vexx do. How it goes around walls is in movement_test, and under water in water_test.
#include "video/follow_camera.hpp"

#include "game/camera_spring.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;

#define CHECK(condition)                                                      \
  do {                                                                        \
    if (!(condition)) {                                                       \
      std::printf("FAILED line %d: %s\n", __LINE__, #condition);              \
      ++failures;                                                             \
    }                                                                         \
  } while (false)

static const SolidWorld kEmpty;

static bool IsNear(float a, float b, float most = 0.05f) { return std::fabs(a - b) < most; }
static float Flat(const Vector& v) { return std::hypot(v[0], v[2]); }

static void Wait(FollowCamera& camera, const Vector& target, float seconds, const Vector& velocity = {}, const std::optional<Vector>& ahead = {}) {
  for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
    camera.Step(kEmpty, target, velocity, {}, ahead);
}

static void TestDistances() {
  FollowCamera camera;
  camera.Start({}, 0);
  Wait(camera, {}, 2);
  CHECK(IsNear(Flat(camera.eye), 4));
  // Four times the same, as in most levels
  camera.SetDistances({8, 8, 8, 8});
  Wait(camera, {}, 0.1f);
  CHECK(Flat(camera.eye) > 4.1f && Flat(camera.eye) < 8); // little by little
  Wait(camera, {}, 3);
  CHECK(IsNear(Flat(camera.eye), 8));
  camera.Start({1, 0, 0}, 0); // it begins anew and remembers it
  CHECK(IsNear(Flat(camera.eye - Vector{1, 0, 0}), 8));
  camera.SetDistances({FollowCamera::kUsual, FollowCamera::kUsual, FollowCamera::kUsual, FollowCamera::kUsual});
  Wait(camera, {1, 0, 0}, 3);
  CHECK(IsNear(Flat(camera.eye - Vector{1, 0, 0}), 4));
  // Between the second and the third it stays, as long as he moves
  camera.SetDistances({3, 6, 8, 10});
  Wait(camera, {1, 0, 0}, 4, {0, 1, 0.001f});
  CHECK(IsNear(Flat(camera.eye - Vector{1, 0, 0}), 6, 0.2f));
  Wait(camera, {1, 0, 0}, 4);
  CHECK(IsNear(Flat(camera.eye - Vector{1, 0, 0}), 7, 0.2f));
}

static void TestHeights() {
  FollowCamera camera;
  camera.SetHeights(6, 10);
  camera.Start({}, 0);
  CHECK(IsNear(camera.eye[1], 8));
  camera.SetHeights(FollowCamera::kUsual, 6); // only one of them
  Wait(camera, {}, 1);
  camera.Start({}, 0);
  CHECK(IsNear(camera.eye[1], 3));
  camera.SetHeights(FollowCamera::kUsual, FollowCamera::kUsual);
  camera.Start({}, 0);
  CHECK(IsNear(camera.eye[1], 1));
}

static void TestMargin() {
  FollowCamera camera;
  camera.Start({}, 0);
  camera.SetMargin(1.5f);
  Wait(camera, {}, 2);
  CHECK(IsNear(Flat(camera.eye), 5.5f));
  camera.SetMargin(0);
  Wait(camera, {}, 2);
  CHECK(IsNear(Flat(camera.eye), 4));
}

static void TestKeep() {
  FollowCamera camera;
  camera.Start({}, 0);
  camera.Keep(7, {3, 0, 0}, true);
  Wait(camera, {}, 5);
  CHECK(IsNear(camera.lookAt[0], 1.5f)); // half of the way
  CHECK(IsNear(Flat(camera.eye - camera.lookAt), 5.5f, 0.1f)); // and as much farther away
  camera.MoveKept([](std::size_t object) { return Vector{object == 7 ? 20.0f : 0.0f, 0, 0}; });
  Wait(camera, {}, 5);
  CHECK(IsNear(camera.lookAt[0], 0)); // too far away
  camera.MoveKept([](std::size_t) { return Vector{-3, 0, 0}; });
  Wait(camera, {}, 5);
  CHECK(IsNear(camera.lookAt[0], -1.5f));
  camera.Release(7);
  Wait(camera, {}, 5);
  CHECK(IsNear(camera.lookAt[0], 0) && IsNear(Flat(camera.eye), 4));
  camera.Keep(8, {30, 0, 0}, false); // also from far away
  Wait(camera, {}, 5);
  CHECK(IsNear(camera.lookAt[0], 15, 0.1f));
}

static void TestStanding() {
  FollowCamera camera;
  camera.Start({}, 0);
  camera.Stand(true);
  const Vector eye = camera.eye;
  Wait(camera, {10, 0, 0}, 2);
  CHECK(camera.eye == eye && IsNear(camera.lookAt[0], 10));
  camera.Stand(false);
  Wait(camera, {10, 0, 0}, 3);
  CHECK(IsNear(Flat(camera.eye - Vector{10, 0, 0}), 4, 0.2f));
}

static void TestBehind() {
  FollowCamera camera;
  camera.Start({}, 0); // at +Z
  camera.StayBehind(FollowCamera::Place{{0, 0.4f, 1.5f}, 0.1f, 90, 0});
  const Vector ahead = {1, 0, 0};
  Wait(camera, {}, 30, {}, ahead);
  CHECK(IsNear(camera.eye[0], -1.5f, 0.2f) && IsNear(camera.eye[1], 0.4f, 0.4f) && IsNear(camera.eye[2], 0, 0.4f));
}

static float YawOf(const FollowCamera& camera, const Vector& target) {
  return std::atan2(camera.eye[0] - target[0], camera.eye[2] - target[2]);
}

static void TestTurnBehind() {
  FollowCamera camera;
  camera.Start({}, 0);
  camera.TurnBehind(2.5f);
  Wait(camera, {}, 0.1f);
  CHECK(YawOf(camera, {}) > 0.02f && YawOf(camera, {}) < 1.5f);
  Wait(camera, {}, 1.5f);
  CHECK(IsNear(YawOf(camera, {}), 2.5f, 0.1f));
  camera.TurnBehind(0); // the player has another wish
  camera.Step(kEmpty, {}, {}, {0, 0, 5, 0});
  const float yaw = YawOf(camera, {});
  Wait(camera, {}, 1);
  CHECK(IsNear(YawOf(camera, {}), yaw, 0.3f));
}

// He stands beside a long wall. The camera behind him goes a little to the free side, and not without a wall.
static void TestAwayFromWalls() {
  const auto aside = [](bool hasWall) {
    CollisionMesh mesh;
    mesh.corners = {{0.7f, -20, -20}, {0.7f, -20, 20}, {0.7f, 20, 20}, {0.7f, 20, -20}};
    mesh.faces.push_back({{0, 1, 2}, {-1, 0, 0}, 0});
    mesh.faces.push_back({{0, 2, 3}, {-1, 0, 0}, 0});
    CollisionMesh::Node node{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2};
    mesh.faceLists = {0, 1};
    mesh.nodes.push_back(node);
    SolidWorld world;
    if (hasWall)
      world.Place(world.AddMesh(std::move(mesh)), {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}});
    FollowCamera camera;
    camera.Start({}, 0);
    for (int i = 0; i < 120; ++i)
      camera.Step(world, {}, {}, {});
    return camera.eye[0];
  };
  CHECK(std::fabs(aside(false)) < 0.01f);
  CHECK(aside(true) < -0.05f && aside(true) > -2);
}

// The camera stands, and what pulls its look is a little farther away than itself, behind it. It does not turn around.
static void TestNoFlip() {
  FollowCamera camera;
  camera.Start({}, 0);
  camera.Stand(true);
  camera.Keep(7, {0, 0, 5}, true);
  camera.Keep(8, {0, 0, 5}, true);
  Wait(camera, {}, 10);
  CHECK(camera.lookAt[2] > 3.5f && camera.lookAt[2] < camera.eye[2]);
}

static void TestSlopes() {
  FollowCamera camera;
  camera.Start({}, 0);
  camera.Walks(true);
  Wait(camera, {}, 20);
  CHECK(IsNear(camera.lookAt[1], 0.75f)); // over him while he stands
  camera.Walks(false);
  Wait(camera, {}, 20);
  CHECK(IsNear(camera.lookAt[1], 0));

  // He runs up a slope, and down one, away from it: 3 seconds with 6 a second.
  const auto run = [](float slope, float turn) {
    FollowCamera behind;
    behind.Start({}, 0);
    Vector him{};
    const Vector velocity = {0, 6 * slope, -6};
    for (int i = 0; i < 180; ++i) {
      him = him + velocity * (1 / 60.0f);
      behind.Walks(true, slope, velocity[1] / 60, 0.3f);
      behind.Step(kEmpty, him, velocity, {turn, 0});
    }
    return std::array<float, 2>{behind.eye[1] - him[1], behind.lookAt[1] - him[1]};
  };
  const auto level = run(0, 0), up = run(0.5f, 0), down = run(-0.5f, 0);
  // Uphill the eye trails him by its spring: 3 m/s up * 8.94 / 40 = 0.67 lower than on level ground.
  CHECK(up[0] < level[0] && IsNear(up[0], level[0] - 0.67f, 0.15f) && IsNear(up[1], 0.75f, 0.3f));
  CHECK(down[0] > level[0] + 0.5f && down[0] < 6 && IsNear(down[1], 0.75f, 0.3f)); // higher, to see what is below
  CHECK(run(0.5f, 0.3f)[0] < up[0] - 0.3f); // not while the player turns it
}

static void TestScreenCoordsAndReleaseAll() {
  FollowCamera camera;
  camera.Start({}, 0); // eye at {0, 1, 4}, looking at {0, 0, 0}
  const auto center = camera.NormalizedScreenCoordinates(camera.lookAt);
  CHECK(IsNear(center[0], 0.0f, 0.02f) && IsNear(center[1], 0.0f, 0.02f));
  const auto right = camera.NormalizedScreenCoordinates({1.5f, 0, 0});
  const auto above = camera.NormalizedScreenCoordinates({0, 1.5f, 0});
  const auto below = camera.NormalizedScreenCoordinates({0, -1.5f, 0});
  CHECK(right[0] > 0.2f && right[0] <= 1.0f);
  CHECK(above[1] > 0.2f && above[1] <= 1.0f);
  CHECK(below[1] < -0.2f && below[1] >= -1.0f);

  // ReleaseAll clears temporary battle-cam targets while keeping persistent link-kept targets.
  camera.Keep(10, {4, 0, 0}, true, false);
  camera.Keep(11, {-4, 0, 0}, true, true);
  camera.ReleaseAll();
  Wait(camera, {}, 5);
  CHECK(camera.lookAt[0] < -1.0f); // only persistent object 11 remains

  // SoftLookAt slows look-at transitions briefly.
  FollowCamera fast, soft;
  fast.Start({}, 0);
  soft.Start({}, 0);
  soft.SoftLookAt(0.2f);
  for (int i = 0; i < 6; ++i) {
    fast.Step(kEmpty, {4, 0, 0}, {}, {});
    soft.Step(kEmpty, {4, 0, 0}, {}, {});
  }
  CHECK(soft.lookAt[0] < fast.lookAt[0] * 0.5f);
}

static void TestPortalApproachAndBack() {
  const Matrix through{{{1, 0, 0, 100}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
  const Vector portalMiddle{0, 1, -2}, portalFront{0, 0, 1};
  const Vector exitMiddle{100, 1, -2}, exitFront{0, 0, -1};

  // Non-focus actors are ignored.
  FollowCamera ignored;
  ignored.Start({0, 1, 0}, 0);
  ignored.ActorCrossedPortal(false, portalMiddle, portalFront, through, exitMiddle, exitFront);
  CHECK(!ignored.IsApproachingPortal());

  // Focus actor crosses: 0.7 s to 5 m in front, 0.6 s to 0.4 m, then crosses via `through` and settles on the exit side.
  FollowCamera cross;
  cross.Start({0, 1, 0}, 0);
  cross.ActorCrossedPortal(true, portalMiddle, portalFront, through, exitMiddle, exitFront);
  CHECK(cross.IsApproachingPortal());
  Wait(cross, {0, 1, -4}, 0.75f);
  CHECK(cross.IsApproachingPortal() && cross.eye[0] < 10); // still on entry side after phase 0
  Wait(cross, {0, 1, -4}, 0.7f);
  CHECK(!cross.IsApproachingPortal() && cross.eye[0] > 90); // crossed to exit side!
  Wait(cross, {100, 1, -6}, 1.0f);
  CHECK(std::fabs(std::fabs(cross.eye[0] - 100) - 0.7f) < 0.2f); // settled beside exit rift

  // Focus actor comes back through the rift before the camera finishes crossing: stays on entry side.
  FollowCamera back;
  back.Start({0, 1, 0}, 0);
  back.ActorCrossedPortal(true, portalMiddle, portalFront, through, exitMiddle, exitFront);
  Wait(back, {0, 1, -4}, 0.4f);
  CHECK(back.IsApproachingPortal());
  const Vector beforeReturn = back.eye;
  back.ActorCrossedPortal(true, portalMiddle, portalFront, through, exitMiddle, exitFront);
  CHECK(!back.IsApproachingPortal());
  CHECK(IsNear(back.eye[0], beforeReturn[0], 0.05f) && back.eye[0] < 10); // never teleported to x=100
}

int main() {
  // CGameSettings, taken in CBlendedCamera::Setup: a little less than critically damped (12.65), so the eye swings slightly past its place.
  CHECK(kCameraStiffness == 40.0f && kCameraDamping == 8.94f && kCameraDamping < 2 * std::sqrt(kCameraStiffness));
  TestScreenCoordsAndReleaseAll();
  TestPortalApproachAndBack();
  TestSlopes();
  TestNoFlip();
  TestTurnBehind();
  TestAwayFromWalls();
  TestDistances();
  TestHeights();
  TestMargin();
  TestKeep();
  TestStanding();
  TestBehind();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures == 0 ? 0 : 1;
}
