// Tests of what Vexx's body does on top of his animations, with a skeleton made here.
#include "player/play.hpp"
#include "player/vexx_posture.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static constexpr float kRadians = 3.14159265f / 180;
static bool Near(const Vector& a, const Vector& b, float most = 0.01f) { return Length(a - b) < most; }

// As many bones as he has. They stand one on top of the other: hips, back, chest, neck and head. The feet hang on the hips.
static Character MakeBody() {
  Character body;
  for (int i = 0; i < 54; ++i) {
    Character::Bone bone;
    bone.parent = i == 0 ? -1 : i <= 4 ? i - 1 : i == 9 || i == 10 ? 4 : 0;
    bone.offset = i == 0 ? Vector{} : i <= 4 ? Vector{0, 0.1f, 0} : i == 47 || i == 51 ? Vector{0, -0.5f, 0} : Vector{};
    bone.restTurn = {0, 0, 0, 1};
    body.bones.push_back(bone);
  }
  return body;
}
static std::vector<Animation::Key> MakePose() {
  std::vector<Animation::Key> pose(54);
  for (auto& key : pose)
    key.turn = {0, 0, 0, 1};
  pose[0].move = {0, 0.62f, 0};
  return pose;
}
static Vector UpOf(const Matrix& bone) { return Rotate(bone, {0, 1, 0}); }

// A floor through height 0 that goes up towards smaller x by this many degrees, so that its normal looks to larger x
static SolidWorld MakeFloor(float degrees) {
  const float rise = 50 * std::tan(degrees * kRadians);
  CollisionMesh mesh;
  mesh.corners = {{-50, rise, -50}, {-50, rise, 50}, {50, -rise, 50}, {50, -rise, -50}};
  const Vector normal = Direction(Cross(mesh.corners[1] - mesh.corners[0], mesh.corners[2] - mesh.corners[0]), {});
  mesh.faces = {{{0, 1, 2}, normal, 0}, {{0, 2, 3}, normal, 0}};
  mesh.faceLists = {0, 1};
  mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  SolidWorld world;
  world.Place(world.AddMesh(mesh), kNoChange);
  return world;
}

static VexxSettings MakeSettings() {
  VexxSettings settings;
  settings.Get(Clip::Idle).turnsHead = settings.Get(Clip::Run).turnsHead = true;
  return settings;
}

// He falls on the floor, and stands there for two seconds.
static Vexx StandOn(const SolidWorld& world, const VexxSettings& settings) {
  Vexx vexx;
  vexx.position = {0, 1.5f, 0};
  for (int i = 0; i < 120; ++i)
    vexx.Step(settings, world, {}, 0);
  return vexx;
}

static void TestSlope() {
  const auto body = MakeBody();
  const auto settings = MakeSettings();
  const auto world = MakeFloor(20);
  const Vexx vexx = StandOn(world, settings);
  CHECK(vexx.onGround);
  VexxPosture posture;
  for (int i = 0; i < 120; ++i)
    posture.Update(settings, vexx, Clip::Idle, std::nullopt, 1.0f / 60);
  const Vector ground = {std::sin(20 * kRadians), std::cos(20 * kRadians), 0};
  for (const float yaw : {0.0f, 1.0f}) { // wherever he looks, his legs stand on the ground, and his back is upright
    const Matrix place = {{{std::cos(yaw), 0, std::sin(yaw), 0}, {0, 1, 0, 0}, {-std::sin(yaw), 0, std::cos(yaw), 0}}};
    const auto bones = posture.PoseBones(body, MakePose(), place, world);
    CHECK(Near(Rotate(place, UpOf(bones[0])), ground));
    CHECK(Near(UpOf(bones[1]), {0, 1, 0}));
    CHECK(Near(UpOf(bones[4]), {0, 1, 0}));
    for (std::size_t i = 1; i < bones.size(); ++i) { // no bone gets longer
      const auto parent = static_cast<std::size_t>(body.bones[i].parent);
      const float length = Length(JointOf(body, bones, i) - JointOf(body, bones, parent));
      CHECK(std::fabs(length - Length(body.bones[i].offset)) < 0.001f);
    }
  }
}

static void TestFlat() {
  const auto settings = MakeSettings();
  const auto world = MakeFloor(0);
  const Vexx vexx = StandOn(world, settings);
  VexxPosture posture;
  posture.Update(settings, vexx, Clip::Idle, std::nullopt, 1.0f / 60);
  const auto body = MakeBody();
  const auto bones = posture.PoseBones(body, MakePose(), kNoChange, world), usual = PoseBones(body, MakePose());
  for (std::size_t i = 0; i < bones.size(); ++i)
    for (std::size_t row = 0; row < 3; ++row)
      for (std::size_t column = 0; column < 4; ++column)
        CHECK(std::fabs(bones[i][row][column] - usual[i][row][column]) < 0.001f);
}

static void TestCurve() {
  const auto settings = MakeSettings();
  const auto world = MakeFloor(0);
  const auto body = MakeBody();
  for (const float side : {1.0f, -1.0f}) {
    Vexx vexx = StandOn(world, settings);
    VexxPosture posture;
    float yaw = 0;
    for (int i = 0; i < 60; ++i) {
      vexx.velocity = Vector{-std::sin(yaw), 0, -std::cos(yaw)} * 7;
      posture.Update(settings, vexx, Clip::Run, std::nullopt, 1.0f / 60);
      yaw += side * 3 * kRadians;
    }
    // 3 degrees in a frame, half of it, times 7
    const auto bones = posture.PoseBones(body, MakePose(), kNoChange, world);
    CHECK(Near(UpOf(bones[1]), {-side * std::sin(10.5f * kRadians), std::cos(10.5f * kRadians), 0}));
    CHECK(Near(UpOf(bones[0]), {0, 1, 0}));
    const auto before = posture.PoseBones(body, MakePose(), kNoChange, world);
    posture.Update(settings, vexx, Clip::Run, std::nullopt, 0); // the game stands still
    CHECK(Near(UpOf(posture.PoseBones(body, MakePose(), kNoChange, world)[1]), UpOf(before[1])));
    for (int i = 0; i < 120; ++i)
      posture.Update(settings, vexx, Clip::Run, std::nullopt, 1.0f / 60);
    CHECK(Near(UpOf(posture.PoseBones(body, MakePose(), kNoChange, world)[1]), {0, 1, 0}));
  }
}

static void TestHead() {
  const auto settings = MakeSettings();
  const auto world = MakeFloor(0);
  const auto body = MakeBody();
  const Vexx vexx = StandOn(world, settings);
  // With this turn, his head looks straight ahead: half a turn around x after a quarter around z. Then along yaw
  const auto headFor = [&](const Vector& place, Clip clip, float seconds) {
    VexxPosture posture;
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
      posture.Update(settings, vexx, clip, place, 1.0f / 60);
    CHECK(posture.LooksAtSomething() == (clip == Clip::Idle || (clip == Clip::Run && seconds > 1)));
    return posture.PoseBones(body, MakePose(), kNoChange, world)[4];
  };
  const auto ahead = headFor(vexx.position + Vector{0, 0, -5}, Clip::Idle, 5);
  const auto left = headFor(vexx.position + Vector{-3, 0, -3}, Clip::Idle, 5);
  const auto behind = headFor(vexx.position + Vector{-5, 0, 1}, Clip::Idle, 5);
  // The third axis of the bone is what looks ahead: it turns with the thing, but not more than 60 degrees.
  const Vector axis = Rotate(ahead, {0, 0, 1});
  const auto turned = [&](float degrees) {
    const float s = std::sin(degrees * kRadians), c = std::cos(degrees * kRadians);
    return Vector{c * axis[0] + s * axis[2], axis[1], -s * axis[0] + c * axis[2]};
  };
  CHECK(Near(axis, {0, 0, -1}));
  CHECK(Near(Rotate(left, {0, 0, 1}), turned(45)));
  CHECK(Near(Rotate(behind, {0, 0, 1}), turned(60)));
  // Not while he begins to run, nor in animations that forbid it
  CHECK(Near(UpOf(headFor(vexx.position + Vector{-3, 0, -3}, Clip::Run, 0.5f)), {0, 1, 0}));
  CHECK(Near(UpOf(headFor(vexx.position + Vector{-3, 0, -3}, Clip::Slash1, 3)), {0, 1, 0}));
  headFor(vexx.position + Vector{-3, 0, -3}, Clip::Run, 3);
}

static void TestInterest() {
  auto world = MakeFloor(0);
  const Vector eye = {0, 0.62f, 0};
  const Interest near{{0, 1, -4}, 10, {}}, far{{2, 1, -8}, 10, {}}, huge{{-3, 1, -20}, 1000, {}}, behind{{0, 1, 4}, 10, {}}, tooFar{{0, 1, -4}, 3, {}};
  CHECK(FindInterest({far, near}, eye, 0, world) == near.place);
  CHECK(FindInterest({near, huge}, eye, 0, world) == huge.place); // what counts is the part of its range
  CHECK(!FindInterest({behind, tooFar}, eye, 0, world));
  CHECK(FindInterest({behind}, eye, 180 * kRadians, world) == behind.place);
  CHECK(!FindInterest({}, eye, 0, world));
  // Below the floor, unless it is the floor itself
  CHECK(!FindInterest({{{0, -1, -2}, 10, {}}}, eye, 0, world));
  CHECK(FindInterest({{{0, -1, -2}, 10, 0}}, eye, 0, world).has_value());
}

// His arm points from its shoulder to a place, wherever he stands and looks. The first axis of its bones goes along the arm.
static void TestArm() {
  const auto body = MakeBody();
  const SolidWorld world;
  const float s = std::sin(0.7f), c = std::cos(0.7f);
  const Matrix place = {{{c, 0, s, 4}, {0, 1, 0, 2}, {-s, 0, c, -3}}};
  VexxPosture posture;
  const Vector aim = {9, 5, -12};
  posture.PointAt(aim);
  const auto bones = posture.PoseBones(body, MakePose(), place, world);
  const auto joint = JointOf(body, bones, 29);
  const Vector way = Direction(aim - Transform(place, {joint[0], joint[1], joint[2]}), {});
  for (std::size_t bone = 29; bone <= 32; ++bone)
    CHECK(Near(Rotate(place, Rotate(bones[bone], {1, 0, 0})), way));
  posture.PointAt(std::nullopt);
  CHECK(Near(Rotate(posture.PoseBones(body, MakePose(), place, world)[29], {1, 0, 0}), {1, 0, 0}));
}

// He hangs in front of a wall: the nearer it is, the more his legs bend.
static void TestLegs() {
  const auto body = MakeBody();
  const auto settings = MakeSettings();
  const auto bendAt = [&](float distance, Vexx::Action action) {
    CollisionMesh mesh;
    Vexx vexx;
    vexx.position = {0, 5, 0};
    vexx.action = action;
    const Vector ahead = vexx.Forward(), right = Cross(ahead, {0, 1, 0});
    const Vector middle = vexx.position + ahead * distance;
    mesh.corners = {middle - right * 9 - Vector{0, 9, 0}, middle + right * 9 - Vector{0, 9, 0}, middle + right * 9 + Vector{0, 9, 0}, middle - right * 9 + Vector{0, 9, 0}};
    const Vector normal = ahead * -1;
    mesh.faces = {{{0, 1, 2}, normal, 0}, {{0, 2, 3}, normal, 0}};
    mesh.faceLists = {0, 1};
    mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
    SolidWorld world;
    world.Place(world.AddMesh(mesh), kNoChange);
    VexxPosture posture;
    posture.Update(settings, vexx, Clip::Idle, std::nullopt, 1.0f / 60);
    const auto bones = posture.PoseBones(body, MakePose(), PlaceOf(vexx), world);
    const Vector left = Rotate(bones[45], {1, 0, 0}), other = Rotate(bones[49], {1, 0, 0});
    CHECK(Near(left, other));
    return std::atan2(-left[2], left[0]) / kRadians;
  };
  const float far = bendAt(0.1f, Vexx::Action::LedgeHang), close = bendAt(-0.2f, Vexx::Action::LedgeHang);
  CHECK(far > 1 && close > far + 10 && close < 70);
  CHECK(std::fabs(bendAt(2, Vexx::Action::LedgeHang)) < 0.01f);
  CHECK(std::fabs(bendAt(-0.2f, Vexx::Action::Fall)) < 0.01f);
}

int main() {
  TestLegs();
  TestArm();
  TestSlope();
  TestFlat();
  TestCurve();
  TestHead();
  TestInterest();
  if (failures == 0)
    std::puts("ok");
  return failures != 0;
}
