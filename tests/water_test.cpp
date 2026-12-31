// Checks how the water of a level is found, and how Vexx swims in it, with things made here. Needs no game files.
#include "player/find_water.hpp"
#include "player/play.hpp"
#include "player/play.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace vexxed;
using namespace vexxed::vector_math;
using Action = Vexx::Action;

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
constexpr float kCamera = -kPi / 2; // it looks towards larger x, so pushing forward goes there

static void Add(CollisionMesh& mesh, const Vector& a, const Vector& b, const Vector& c, const Vector& d) {
  const auto first = static_cast<std::uint32_t>(mesh.corners.size());
  mesh.corners.insert(mesh.corners.end(), {a, b, c, d});
  const Vector normal = Direction(Cross(b - a, c - a), {});
  for (const std::array<std::uint32_t, 3>& corners : {std::array{first, first + 1, first + 2}, std::array{first, first + 2, first + 3}}) {
    mesh.faceLists.push_back(static_cast<std::uint32_t>(mesh.faces.size()));
    mesh.faces.push_back({corners, normal, 0});
  }
}
static void Finish(CollisionMesh& mesh, const Vector& low, const Vector& high) {
  mesh.nodes = {{low, high, {}, 0, static_cast<std::uint32_t>(mesh.faces.size())}};
}

// A box of water from x -20 to 20, its surface at height 0. The shore begins at x 10 with a slope up to height 2, or with a wall.
static SolidWorld Pool(float depth, bool hasWall) {
  CollisionMesh mesh;
  const float bottom = -depth, foot = hasWall ? 10.0f : 10 - depth * 3, top = hasWall ? 0.5f : 2.0f, edge = hasWall ? 10.0f : 16.0f;
  Add(mesh, {-40, bottom, -40}, {-40, bottom, 40}, {foot, bottom, 40}, {foot, bottom, -40});
  Add(mesh, {foot, bottom, -40}, {foot, bottom, 40}, {edge, top, 40}, {edge, top, -40});
  Add(mesh, {edge, top, -40}, {edge, top, 40}, {60, top, 40}, {60, top, -40});
  Finish(mesh, {-1000, -1000, -1000}, {1000, 1000, 1000});
  SolidWorld world;
  world.Place(world.AddMesh(mesh), kNoChange);
  Water water;
  water.place = PlaceObject({0, -10, 0}, {}, {40, 20, 40});
  water.drag = 2;
  world.SetWater({water});
  return world;
}

struct Try {
  SolidWorld world;
  VexxSettings settings;
  Vexx vexx;
  Try(SolidWorld level, const Vector& position) : world(std::move(level)) {
    vexx.position = position;
    vexx.yaw = kCamera;
    settings.Get(Clip::LeapToShore).length = 1;
  }
  void Run(float seconds, VexxControls controls) {
    for (int i = 0; i < static_cast<int>(std::lround(seconds / Vexx::kStep)); ++i) {
      vexx.Step(settings, world, controls, kCamera);
      controls.jump = false;
    }
  }
  void Stroke() {
    Run(0.3f, Swim(1));
    Run(0.4f, {});
  }
  // Up to the surface, and there he waits.
  void Rise() {
    for (int i = 0; i < 300 && !IsAtSurface(); ++i)
      Run(Vexx::kStep, Swim(-1));
    Run(1, {});
  }
  static VexxControls Swim(float forward, float right = 0) {
    VexxControls controls{right, forward};
    controls.swim = 1;
    return controls;
  }
  bool IsAtSurface() const { return vexx.action == Action::SurfaceIdle || vexx.action == Action::SurfaceSwim; }
};

// A level can hold him, for example while a door opens. Then swimming does not bring him from his place.
static void TestStaying() {
  const SolidWorld world = Pool(10, false);
  const VexxSettings settings;
  Play play({0, -5, 0}, 0, -100);
  const VexxControls controls = Try::Swim(-1);
  for (int i = 0; i < 30; ++i)
    play.Update(settings, world, controls, {}, Vexx::kStep);
  CHECK(play.Get().IsUnderWater());
  const Vector place = play.Get().position;
  for (int i = 0; i < 30; ++i) {
    play.Stay();
    play.Update(settings, world, controls, {}, Vexx::kStep);
  }
  CHECK(play.Get().IsUnderWater() && play.Get().position == place);
  for (int i = 0; i < 30; ++i)
    play.Update(settings, world, controls, {}, Vexx::kStep);
  CHECK(play.Get().position != place);
}

// He falls out of the level. With his last life he does not come back.
static void TestLastLife() {
  const SolidWorld world;
  const VexxSettings settings;
  const auto fall = [&](Play& play) {
    int deaths = 0;
    for (int i = 0; i < 300; ++i) {
      play.Update(settings, world, {}, {}, Vexx::kStep);
      deaths += play.TakeDeath();
    }
    return deaths;
  };
  Play play({0, 0, 0}, 0, -10);
  CHECK(fall(play) > 1 && play.Get().position[1] > -11);
  Play last({0, 0, 0}, 0, -10);
  last.SetLastLife(true);
  CHECK(fall(last) == 1 && last.Get().position[1] < -10);
}

static void TestShapes() {
  Water box;
  box.place = PlaceObject({10, 0, 0}, {0, 90, 0}, {2, 4, 8});
  CHECK(box.Contains({13.9f, 1.9f, 0.9f}) && !box.Contains({14.1f, 0, 0}) && !box.Contains({10, 2.1f, 0}) && !box.Contains({10, 0, 1.1f}));
  Water cylinder = box;
  cylinder.shape = Water::Shape::Cylinder;
  CHECK(cylinder.Contains({13.9f, 1.9f, 0}) && !cylinder.Contains({13.9f, 0, 0.9f}));
  Water sphere;
  sphere.shape = Water::Shape::Sphere;
  sphere.place = PlaceObject({}, {}, {10, 10, 10});
  CHECK(sphere.Contains({0, 4.9f, 0}) && !sphere.Contains({4, 4, 0}));
  sphere.removed = {box};
  sphere.removed[0].place = PlaceObject({}, {}, {1, 1, 1});
  sphere.added = {box};
  CHECK(!sphere.Contains({}) && sphere.Contains({0, 1, 0}) && sphere.Contains({13, 0, 0}));

  CollisionMesh lake; // a surface at height 0, and a bottom at -2 that is seen from below
  Add(lake, {-1, 0, -1}, {-1, 0, 1}, {1, 0, 1}, {1, 0, -1});
  Add(lake, {-1, -2, -1}, {1, -2, -1}, {1, -2, 1}, {-1, -2, 1});
  Finish(lake, {-1, -2, -1}, {1, 0, 1});
  Water mesh;
  mesh.shape = Water::Shape::Mesh;
  mesh.mesh = std::make_shared<const CollisionMesh>(lake);
  CHECK(mesh.Contains({0.3f, -1, 0}) && !mesh.Contains({0, 0.5f, 0}) && !mesh.Contains({0, -2.5f, 0}) && !mesh.Contains({1.5f, -1, 0}));
  mesh.mesh = nullptr;
  CHECK(!mesh.Contains({0, -1, 0}));
}

static void TestFinding() {
  LinkedLevel level;
  const auto add = [&](std::uint32_t id, const char* code, float x, float density) {
    LinkedLevel::Type type;
    type.code = code;
    LinkedLevel::Object object;
    object.id = id;
    object.type = std::make_shared<const LinkedLevel::Type>(type);
    object.place = PlaceObject({x, 0, 0}, {}, {2, 2, 2});
    object.region = {density, 2, true};
    level.objects.push_back(object);
  };
  const auto merge = [](std::uint32_t id, double type) {
    Link link;
    link.cause.kind = CauseKind::Setup;
    LinkEvent event;
    event.kind = EventKind::MergeRegion;
    event.id = id;
    event.parameters.values.push_back({"type", "", type});
    link.events = {event};
    return link;
  };
  add(1, "BoxRegion", 0, 1);
  add(2, "SphereRegion", 10, 0); // no water, but a part of it
  add(3, "BoxRegion", 1, 0);     // a hole
  add(4, "BoxRegion", 20, 0);    // no water
  add(5, "Player", 30, 1);       // no region
  add(6, "BoxRegion", 40, 1);
  level.objects[5].region.isOn = false;
  level.objects[0].links = LinkSet({merge(2, 0), merge(3, 1), merge(77, 0)});
  SolidWorld world;
  const auto found = FindWater(level, [](const std::string&, std::string&) { return std::nullopt; });
  CHECK(found.size() == 1);
  world.SetWater(found);
  CHECK(world.FindWater({-0.9f, 0, 0}) && !world.FindWater({0.5f, 0, 0}) && world.FindWater({10, 0, 0}));
  CHECK(!world.FindWater({20, 0, 0}) && !world.FindWater({30, 0, 0}) && !world.FindWater({40, 0, 0}));
  CHECK(world.FindWater({-0.9f, 0, 0}) && world.FindWater({-0.9f, 0, 0})->drag == 2);
}

static void TestSurface() {
  // He falls into the water, and stays below the surface.
  Try t(Pool(8, false), {-10, 3, 0});
  t.Run(0.8f, {});
  CHECK(t.vexx.action == Action::WaterIdle && t.vexx.position[1] < -0.3f);
  Try floats(Pool(8, false), {-10, -0.1f, 0});
  floats.Rise();
  CHECK(floats.vexx.action == Action::SurfaceIdle && Near(floats.vexx.position[1], -0.25f));
  // A turn that he has begun goes on when the stick is let go.
  Try turns = floats;
  turns.Run(0.05f, {0, -1});
  turns.Run(2, {});
  CHECK(std::cos(turns.vexx.yaw - floats.vexx.yaw) < -0.99f);
  floats.Run(4, {});
  const float still = floats.vexx.position[0];
  floats.Run(1, {0, 1}); // the stick only turns him
  CHECK(floats.vexx.action == Action::SurfaceIdle && Near(floats.vexx.position[0], still, 0.3f));
  floats.Run(0.8f, {1, 0});
  CHECK(std::fabs(std::remainder(floats.vexx.yaw - (kCamera - kPi / 2), 2 * kPi)) < 0.05f);
  floats.Run(0.8f, {0, 1});
  // Strokes: about 2.6 a second is the fastest
  for (int i = 0; i < 4; ++i)
    floats.Stroke();
  CHECK(floats.vexx.action == Action::SurfaceSwim && floats.vexx.velocity[0] > 1.5f && floats.vexx.velocity[0] < 4.5f);
  CHECK(Near(floats.vexx.position[1], -0.25f) && floats.vexx.position[0] > still + 2);
  floats.Run(4, {});
  CHECK(floats.vexx.action == Action::SurfaceIdle && floats.vexx.velocity[0] < 0.4f);
  // Out of the water with a jump, and back into it
  VexxControls jump;
  jump.jump = jump.jumpHeld = true;
  floats.Run(0.3f, jump);
  CHECK(floats.vexx.action == Action::Jump && floats.vexx.position[1] > 1);
  floats.Run(3, {});
  CHECK(!floats.vexx.onGround && (floats.IsAtSurface() || floats.vexx.IsUnderWater()));
}

static void TestDiving() {
  Try t(Pool(12, false), {-15, -0.2f, 0});
  t.Rise();
  VexxControls crouch;
  crouch.crouchHeld = true;
  t.Run(0.1f, crouch);
  CHECK(t.vexx.IsUnderWater() && t.vexx.lean < -1 && t.vexx.velocity[1] < -2);
  t.Run(0.5f, crouch);
  CHECK(t.vexx.IsUnderWater() && t.vexx.position[1] < -1);
  // Pushed forward, he swims down; pulled back, up.
  t.Run(0.5f, Try::Swim(0.5f));
  CHECK(t.vexx.action == Action::WaterSwimDown);
  const float deep = t.vexx.position[1];
  t.Run(0.6f, Try::Swim(-1));
  CHECK(t.vexx.action == Action::WaterSwimUp && deep < -2 && t.vexx.lean > -1);
  // Straight ahead, the water allows about 8.2 a second.
  Try fast(Pool(12, true), {-18, -5, 0});
  fast.Run(1.5f, Try::Swim(0));
  CHECK(fast.vexx.action == Action::WaterSwim && Near(fast.vexx.velocity[0], 8.16f, 0.3f) && Near(fast.vexx.position[1], -5, 0.2f));
  // To the right, and he lies on his right side
  fast.Run(0.3f, Try::Swim(0, 1));
  CHECK(fast.vexx.bank < -0.2f && fast.vexx.Forward()[2] > 0.5f);
  // Without the button he gets slower, and does not sink.
  fast.Run(3, {});
  CHECK(fast.vexx.action == Action::WaterIdle && Length(fast.vexx.velocity) < 0.5f && Near(fast.vexx.position[1], -5, 0.3f));
  // Up to the surface
  fast.Run(3, Try::Swim(-1));
  CHECK(fast.IsAtSurface() && Near(fast.vexx.position[1], -0.25f));
}

static void TestShore() {
  // He runs down the slope into the water, and swims back until he stands.
  Try t(Pool(4, false), {15, 3, 0});
  t.Run(0.5f, {});
  CHECK(t.vexx.onGround);
  t.Run(2, {0, -1});
  CHECK(t.IsAtSurface() && !t.vexx.onGround && Near(t.vexx.position[1], -0.25f));
  t.Run(2, {0, 1});
  for (int i = 0; i < 12 && !t.vexx.onGround; ++i)
    t.Stroke();
  CHECK(t.vexx.onGround && !t.world.FindWater(t.vexx.position));
  t.Run(1, {0, 1});
  CHECK(t.vexx.action == Action::Move && t.vexx.position[1] > 0.3f);
  // At a wall he leaps out.
  Try wall(Pool(4, true), {5, -0.2f, 0});
  wall.Rise();
  for (int i = 0; i < 12 && wall.vexx.action != Action::LeapToShore; ++i)
    wall.Stroke();
  CHECK(wall.vexx.action == Action::LeapToShore);
  wall.Run(2, {});
  CHECK(wall.vexx.onGround && wall.vexx.position[0] > 10 && wall.vexx.position[1] > 0.5f);
}

// Links change how long his air lasts.
static void TestAirOfLinks() {
  Try t(Pool(12, false), {0, -6, 0});
  t.Run(2, {});
  const auto left = [&] { return t.vexx.AirLeft().value_or(std::array<float, 2>{})[0]; };
  CHECK(Near(left(), 30, 0.1f));
  t.vexx.ChangeAir(6, 0); // the clock stands
  t.Run(5, {});
  CHECK(Near(left(), 30, 0.1f));
  t.vexx.ChangeAir(7, 0);
  t.Run(1, {});
  CHECK(Near(left(), 29, 0.1f));
  t.vexx.ChangeAir(2, 10);
  CHECK(Near(left(), 39, 0.1f));
  t.vexx.ChangeAir(5, 1);
  CHECK(Near(left(), 1, 0.1f));
  const float before = t.vexx.health;
  t.Run(1.2f, {});
  CHECK(t.vexx.health == before - 1 && Near(left(), 16, 0.4f)); // as usual again
}

// Rules of the water that the port once had differently (plans/audit-2026-12-30.md, section 5).
static void TestWaterRules() {
  const auto left = [](const Try& t) { return t.vexx.AirLeft().value_or(std::array<float, 2>{})[0]; };
  VexxControls crouch;
  crouch.crouchHeld = true;
  // A link stops the clock of his air only until he dives the next time.
  {
    Try t(Pool(12, false), {0, -2, 0});
    t.Run(2, {});
    t.vexx.ChangeAir(6, 0);
    t.Run(3, {});
    CHECK(Near(left(t), 30, 0.1f));
    t.Rise();
    CHECK(t.IsAtSurface());
    t.vexx.ChangeAir(6, 0); // at the surface it does nothing
    t.Run(0.1f, crouch);
    CHECK(t.vexx.IsUnderWater());
    t.Run(3, {});
    CHECK(t.vexx.IsUnderWater() && left(t) < 29.5f && left(t) > 28);
  }
  // Out of the swan dive he enters the water steeply down; out of a fall, level.
  for (const bool dives : {false, true}) {
    Try t(Pool(12, false), {0, 110, 0});
    t.Run(t.settings.diveTime + 0.1f, {});
    VexxControls attack;
    attack.attack = attack.attackHeld = dives;
    t.Run(Vexx::kStep, attack);
    CHECK((t.vexx.action == Action::Dive) == dives);
    for (int i = 0; i < 600 && !t.vexx.IsUnderWater(); ++i)
      t.Run(Vexx::kStep, {});
    CHECK(t.vexx.IsUnderWater() && (dives ? t.vexx.lean < -1.2f : std::fabs(t.vexx.lean) < 0.1f));
  }
  // Drowned, he lies level and is sent down at 0.75 m/s.
  {
    Try t(Pool(12, true), {-20, -3, 0});
    t.Run(0.5f, {});
    t.vexx.ChangeAir(0, 0.5f);
    t.Run(0.2f, Try::Swim(1)); // steeply down
    t.vexx.health = 1;
    t.Run(1, Try::Swim(1));
    CHECK(t.vexx.action == Action::Drown);
    t.Run(2, {}); // until the water has stopped what was left of his swimming
    const float height = t.vexx.position[1];
    t.Run(1, {});
    const float sunk = height - t.vexx.position[1]; // the water takes a little of it in each step
    CHECK(t.vexx.lean == 0 && sunk > 0.6f && sunk <= 0.75f && t.vexx.HorizontalSpeed() < 0.05f);
  }
  // A link's protection keeps the hit of the air away, and so does the time in which he is no target. The clock starts again.
  for (const int kind : {0, 1, 2}) {
    Try t(Pool(12, false), {0, -6, 0});
    t.Run(1, {});
    t.vexx.Protect(kind == 1);
    t.vexx.SetTarget(kind != 2);
    t.vexx.ChangeAir(5, 0.5f);
    const float before = t.vexx.health;
    t.Run(1, {});
    CHECK(t.vexx.health == (kind == 0 ? before - 1 : before) && Near(left(t), 16, 0.6f));
  }
}

static void TestAir() {
  Try t(Pool(12, false), {0, -6, 0});
  t.Run(62, {});
  CHECK(t.vexx.action == Action::WaterIdle && !t.vexx.hasDrowned);
  t.Run(1.5f, {});
  CHECK(t.vexx.action == Action::Drown);
  t.Run(1, {});
  CHECK(t.vexx.fadesOut && !t.vexx.hasDrowned); // the picture gets black for 2 seconds
  t.Run(2, {});
  CHECK(t.vexx.hasDrowned);
  // Then he is back at his start, and the camera is right behind him before.
  Play play({0, -6, 0}, kCamera, -100);
  const VexxSettings settings;
  play.Update(settings, t.world, Try::Swim(0), {}, 1);
  const float x = play.Get().position[0];
  CHECK(play.Get().IsUnderWater() && x > 3);
  const Vector him = Transform(play.View(), play.Get().position);
  CHECK(him[2] < -3 && him[2] > -5 && std::fabs(him[0]) < 0.5f);
  play.Update(settings, t.world, {}, {}, 66);
  CHECK(play.Get().position[0] < 1);
}

// He comes up from below: the camera must not stay under water.
static void TestCameraAtSurface() {
  const SolidWorld world;
  FollowCamera camera;
  camera.Start({}, 0);
  const Vector up = Direction({0, 1, -1}, {});
  for (int i = 0; i < 120; ++i)
    camera.Step(world, {}, up, {}, up);
  CHECK(camera.eye[1] < -1);
  for (int i = 0; i < 60; ++i)
    camera.Step(world, {}, {0, 0, -1}, {}, {}, true);
  CHECK(camera.eye[1] > 0.3f && camera.eye[1] <= 1.5f);
}

static void TestMovingWater() {
  SolidWorld world = Pool(10, true);
  Water water;
  water.object = 7;
  water.added.push_back({});
  water.added[0].object = 8;
  world.SetWater({water});
  CHECK(world.FindWater({0, 0.4f, 0}) && !world.FindWater({0, 5, 0}));
  world.MoveWater(8, PlaceObject({0, 5, 0}, {}, {1, 1, 1})); // only its part
  CHECK(world.FindWater({0, 0.4f, 0}) && world.FindWater({0, 5, 0}));
  world.MoveWater(7, PlaceObject({0, 9, 0}, {}, {1, 1, 1}));
  CHECK(!world.FindWater({0, 0.4f, 0}) && world.FindWater({0, 9, 0}));

  // The surface takes him along.
  Try t(Pool(10, true), {0, -3, 0});
  t.Rise();
  CHECK(t.IsAtSurface());
  const float before = t.vexx.position[1];
  for (int i = 1; i <= 60; ++i) {
    t.world.MoveWater(0, PlaceObject({0, -10 + i * 0.05f, 0}, {}, {40, 20, 40}));
    t.Run(Vexx::kStep, {});
  }
  CHECK(t.IsAtSurface() && Near(t.vexx.position[1] - before, 3, 0.1f));
}

static void TestCurrent() {
  RegionPush current;
  current.movement = {-2, 0, 0};
  Try under(Pool(10, true), {0, -5, 0}), above(Pool(10, true), {0, -3, 0});
  above.Rise();
  above.vexx.velocity = {};
  const float start = above.vexx.position[0], height = above.vexx.position[1];
  for (Try* t : {&under, &above})
    for (int i = 0; i < 60; ++i) {
      t->vexx.SetPush(current);
      t->Run(Vexx::kStep, {});
    }
  CHECK(Near(under.vexx.position[0], -2, 0.1f));
  CHECK(above.IsAtSurface() && Near(above.vexx.position[0] - start, -2, 0.1f) && Near(above.vexx.position[1], height, 0.1f));
}

int main() {
  TestAirOfLinks();
  TestMovingWater();
  TestCurrent();
  TestShapes();
  TestStaying();
  TestLastLife();
  TestFinding();
  TestSurface();
  TestDiving();
  TestShore();
  TestAir();
  TestWaterRules();
  TestCameraAtSurface();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures == 0 ? 0 : 1;
}
