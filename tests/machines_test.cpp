// Tests of objects that follow paths, drive each other, are fixed to each other or move to a place, with a level made here.
#include "game/level_links.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.002f) { return std::fabs(a - b) < most; }
static bool Near(const Vector& a, const Vector& b, float most = 0.002f) { return Near(a[0], b[0], most) && Near(a[1], b[1], most) && Near(a[2], b[2], most); }

static LevelPath::Point At(float x, float y, float duration, float pause = 0) {
  LevelPath::Point point;
  point.position = {x, y, 0};
  point.duration = duration;
  point.pause = pause;
  point.tension = 1; // straight, slow at both ends
  return point;
}
using Type = LevelPath::Type;

static void TestPath() {
  // Waits 1 s at the second point; the way back to the first takes the 4 s of the first point.
  const LevelPath loop("a", 1, Type::Loop, true, false, {At(0, 0, 4), At(10, 0, 2, 1), At(10, 10, 2)});
  CHECK(Near(loop.Length(), 9));
  CHECK(Near(loop.Position(0), {0, 0, 0}) && Near(loop.Position(1), {5, 0, 0}) && Near(loop.Position(2.5f), {10, 0, 0}));
  CHECK(Near(loop.Position(4), {10, 5, 0}) && Near(loop.Position(7), {5, 5, 0}));
  CHECK(Near(loop.Position(10), loop.Position(1)) && Near(loop.Position(-2), {5, 5, 0}));
  CHECK(loop.ClosestPoint({9, 8, 0}) == 2 && Near(loop.ArriveTime(2), 5));

  const LevelPath back("b", 1, Type::ThereAndBack, true, false, {At(0, 0, 0, 1), At(10, 0, 2, 1), At(20, 0, 2, 1)});
  CHECK(Near(back.Length(), 12)); // 1 2 1 2 1 2 1 2
  CHECK(Near(back.Position(2), {5, 0, 0}) && Near(back.Position(6.5f), {20, 0, 0}) && Near(back.Position(8), {15, 0, 0}) && Near(back.Position(11), {5, 0, 0}));

  const LevelPath once("c", 1, Type::Once, true, false, {At(0, 0, 0), At(10, 0, 2)});
  CHECK(Near(once.Length(), 2) && Near(once.Position(50), {10, 0, 0}) && Near(once.Position(-5), {0, 0, 0}));
  CHECK(Near(LevelPath("d", 1, Type::Loop, true, false, {At(3, 0, 5)}).Position(2), {3, 0, 0}));

  // Without tension, the curve goes through a point without a corner.
  std::vector<LevelPath::Point> points{At(0, 0, 1), At(1, 0, 1), At(1, 1, 1), At(0, 1, 1)};
  for (auto& point : points)
    point.tension = 0;
  const LevelPath round("e", 1, Type::Loop, true, false, points);
  const Vector before = round.Position(0.99f), at = round.Position(1), after = round.Position(1.01f);
  CHECK(Near(at, {1, 0, 0}) && Near(after[0] - at[0], at[0] - before[0], 0.001f) && Near(after[1] - at[1], at[1] - before[1], 0.001f));

  // A quarter turn around y, half done
  points[1].turn = {0, std::sqrt(0.5f), 0, std::sqrt(0.5f)};
  CHECK(Near(DegreesOf(LevelPath("f", 1, Type::Loop, true, true, points).Turn(0.5f)), {0, 45, 0}, 0.01f));
  for (const Vector& degrees : {Vector{10, 20, 30}, Vector{-70, 170, -100}, Vector{0, -90, 0}, Vector{90, 0, 40}, Vector{-90, 0, 40}})
    CHECK(Near(DegreesOf(PlaceObject({}, degrees, {1, 1, 1})), degrees, 0.05f));
}

static void TestReading() {
  const auto node = [](double x, double time) {
    return Group("node", {{"pos", "", {x, 0, 0}, {}}, {"qrot", "", {0, 0, 0, 1}, {}}, Value("time", time), Value("stoptime", 1), Value("tension", 1)});
  };
  const auto path = LevelPath::Read(Group("path", {Words("type", "PingPong"), Value("id", 7), Value("startatclosestnode", 1), Value("userotation", 0),
                                                   Group("nodes", {node(0, 3), node(4, 2)})}, "Lift"));
  CHECK(path && path->Name() == "Lift" && path->Id() == 7 && path->Kind() == Type::ThereAndBack && path->IsAbsolute() && !path->Turns());
  CHECK(path && Near(path->Length(), 6) && Near(path->Position(2), {2, 0, 0}));
  CHECK(!LevelPath::Read(Group("path", {Words("type", "Open")}, "Empty")));
}

static void TestFollower() {
  const LevelPath loop("a", 1, Type::Loop, false, false, {At(100, 0, 1), At(110, 0, 1), At(120, 0, 1)});
  PathFollower follower;
  CHECK(!follower.IsMoving() && Near(follower.Start(loop, {5, 5, 5}), {5, 5, 5})); // it starts where it stands
  auto reached = follower.Advance(0.5f);
  CHECK(reached.departed == 1u && !reached.arrived && Near(follower.Position(), {10, 5, 5}));
  reached = follower.Advance(0.6f);
  CHECK(reached.arrived == 1u && reached.departed == 2u);
  follower.Do(PathFollower::kStopAt, 0); // also over the end of the round
  for (int i = 0; i < 100; ++i)
    follower.Advance(0.1f);
  CHECK(!follower.IsMoving() && Near(follower.Position(), {5, 5, 5}));
  follower.Do(PathFollower::kGo | PathFollower::kBackward, {});
  reached = follower.Advance(0.5f);
  CHECK(reached.departed == 2u && Near(follower.Position(), {15, 5, 5}));
  follower.Do(PathFollower::kTowards, 0);
  follower.Advance(0.25f);
  CHECK(follower.Position()[0] < 15);
  follower.Do(PathFollower::kJumpTo | PathFollower::kStop, 1);
  CHECK(follower.IsMoving()); // until the object is there
  follower.Advance(0.1f);
  CHECK(!follower.IsMoving() && Near(follower.Position(), {15, 5, 5}));
  follower.Do(PathFollower::kStopOrGo, 77); // no such point: nothing happens
  CHECK(!follower.IsMoving());
  follower.Do(PathFollower::kLeavePath, {});
  CHECK(!follower.Path());

  const LevelPath once("b", 1, Type::Once, true, false, {At(0, 0, 0), At(10, 0, 1)});
  follower = {};
  follower.Start(once, {1, 0, 0});
  reached = follower.Advance(5);
  CHECK(reached.arrived == 1u && !reached.departed && !follower.IsMoving() && Near(follower.Position(), {10, 0, 0}));
  follower.Do(PathFollower::kReverse, {});
  CHECK(follower.IsMoving());
}

struct Log : LevelLinks::Output {
  std::map<std::size_t, int> sounds, moves;
  void Move(std::size_t object) override { ++moves[object]; }
  void PlaySound(std::size_t object, const LinkEvent&) override { ++sounds[object]; }
  std::map<std::size_t, float> kinds;
  void SetSoundCategory(std::size_t category, float volume) override { kinds[category] = volume; }
  std::map<std::pair<int, bool>, float> values{{{1, false}, 1.0f}, {{1, true}, 0.0f}}; // of the sound 1: its volume and its pitch
  float SoundValue(std::size_t, int slot, bool isPitch) override { return values[{slot, isPitch}]; }
  void SetSound(std::size_t, int slot, bool isPitch, float value) override { values[{slot, isPitch}] = value; }
};

// The objects have the numbers 1, 2, ...
struct Scene {
  LinkedLevel level;
  Log log;
  std::unique_ptr<LevelLinks> links;

  Scene() { level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>(); }
  LinkedLevel::Object& Add(const Vector& position, Parts own = {}, const Vector& degrees = {}) {
    LinkedLevel::Object& object = level.objects.emplace_back();
    object.type = level.objects[0].type;
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.position = position;
    object.degrees = degrees;
    object.place = PlaceObject(position, degrees, {1, 1, 1});
    object.links = ReadLinks(Group("actor", std::move(own)));
    return object;
  }
  void Step(int frames = 1, int perSecond = 60) {
    if (!links)
      links = std::make_unique<LevelLinks>(level);
    for (int i = 0; i < frames; ++i)
      links->Update(1.0f / static_cast<float>(perSecond), nullptr, 0.5f, log);
  }
  const LevelLinks::State& Get(std::size_t object) const { return links->Get(object); }
};

static vexxed::TextPart AtStart(Parts events) { return LinkOf(Cause("Setup"), std::move(events)); }
static vexxed::TextPart Drive(int to, int from, double a, int channel, bool sets, Parts more = {}) {
  Parts all{Value("targetid", to), Value("cha", from), Value("a", a), Value("tach", channel - 1), Value("app", sets ? 1 : 0)};
  all.insert(all.end(), more.begin(), more.end());
  return Event("CoCh", std::move(all));
}

static void TestObjectOnPath() {
  Scene scene;
  scene.level.paths.emplace_back("lift", 5, Type::ThereAndBack, true, false, std::vector{At(0, 0, 0, 1), At(0, 10, 2, 1)});
  scene.level.paths.emplace_back("other", 6, Type::Once, true, false, std::vector{At(50, 0, 0), At(60, 0, 1)});
  scene.Add({3, 1, 0}, {LinkOf(Cause("PathArrive", {Value("node", -1), Words("pn", "lift")}), {Event("Play sound")}),
                        LinkOf(Cause("Name", {Words("name", "go")}), {Event("Path", {Value("do", 2), Words("new", "other")})}),
                        LinkOf(Cause("Name", {Words("name", "off")}), {Event("Turn off")})}).pathId = 5;
  scene.Add({}, {LinkOf(Cause("Time of nothing"), {}), AtStart({Event("Name.", {Value("targetid", 1), Words("name", "go"), Value("ed", 7)}),
                                                              Event("Name.", {Value("targetid", 1), Words("name", "off"), Value("ed", 7.5)})})});
  scene.Step();
  CHECK(Near(scene.Get(1).position, {0, 0, 0}));
  scene.Step(119);
  CHECK(Near(scene.Get(1).position, {0, 5, 0}, 0.2f) && scene.log.sounds[1] == 0);
  scene.Step(90);
  CHECK(Near(scene.Get(1).position, {0, 10, 0}) && scene.log.sounds[1] == 1);
  scene.Step(240); // 7.5 s
  CHECK(scene.Get(1).position[0] > 53 && scene.Get(1).position[0] < 57);
  const Vector there = scene.Get(1).position;
  scene.Step(60);
  CHECK(Near(scene.Get(1).position, there, 0.4f));
}

// A manta ray turns its nose to where it swims, and leans while it turns.
static void TestFacing() {
  Scene scene;
  scene.level.paths.emplace_back("up", 5, Type::Once, true, false, std::vector{At(0, 0, 0), At(40, 10, 10)});
  scene.level.paths.emplace_back("still", 6, Type::Once, true, false, std::vector{At(0, 0, 0), At(0, 0, 10)});
  for (const std::uint32_t path : {5u, 6u}) {
    LinkedLevel::Object& ray = scene.Add({});
    ray.pathId = path;
    ray.isSolid = false;
    ray.facing.Apply(Group("actor_variables", {Value("spinay", 100), Value("spinaxt", 1), Value("spinax", 100), Value("spinaxl", 10), Value("spinazt", 1),
                                               Value("spinaz", 50), Value("spinazf", 1), Value("spinazl", 45)}));
  }
  scene.Step(30);
  const Vector turning = scene.Get(1).degrees;
  CHECK(turning[1] < -40 && turning[1] > -60 && turning[2] < -15 && turning[2] > -30);
  CHECK(Near(turning[0], 10, 0.1f)); // the path goes up by 14 degrees
  scene.Step(300);
  const Vector straight = scene.Get(1).degrees;
  CHECK(Near(straight[1], -90, 3) && Near(straight[2], 0, 1) && Near(straight[0], 10, 0.1f));
  CHECK(Near(scene.Get(2).degrees, {0, 0, 0}));
}

// The hum of a creature gets higher and louder when it goes faster, and is silent when it stands.
static void TestSoundOfSpeed() {
  constexpr int kVolume = 44, kPitch = 46, kInSpeed = 53;
  Scene scene;
  LinkedLevel::Object& fly = scene.Add({}, {AtStart({Drive(1, kInSpeed, 0.1, kVolume, true), Drive(1, kInSpeed, 50, kPitch, true)})});
  auto type = std::make_shared<LinkedLevel::Type>();
  type->creature.emplace();
  fly.type = type;
  const auto volume = [&] { return scene.log.SoundValue(1, 1, false); };
  const auto pitch = [&] { return scene.log.SoundValue(1, 1, true); };
  scene.Step(5);
  CHECK(volume() == 0 && pitch() == 0);
  for (int i = 1; i <= 90; ++i) {
    scene.links->MoveCreature(1, {0.1f * static_cast<float>(i), 0, 0}, {}, 1, false, scene.log);
    scene.Step();
  }
  CHECK(Near(volume(), 0.6f, 0.01f) && Near(pitch(), 300, 2)); // 6 metres a second
}

static void TestKindsOfSounds() {
  Scene scene;
  scene.Add({}, {AtStart({Event("Calc.", {Words("f", "m4 = .1")}), Event("Snd", {Value("c", 0x18), Value("v", 1), Value("fnc", 4)}),
                          Event("Snd", {Value("c", 2), Value("v", 0.5)})})});
  scene.Step(2);
  CHECK(scene.log.kinds.size() == 3 && Near(scene.log.kinds[3], 0.1f) && Near(scene.log.kinds[4], 0.1f) && Near(scene.log.kinds[1], 0.5f));
}

static void TestHeld() {
  Scene scene; // held for 1 s at first, later until it is released
  scene.level.paths.emplace_back("lift", 5, Type::Loop, true, false, std::vector{At(0, 0, 4), At(40, 0, 4)});
  auto& lift = scene.Add({}, {LinkOf(Cause("Released"), {Event("Play sound")}), LinkOf(Cause("Held"), {Event("Play sound"), Event("Play sound")})});
  lift.pathId = 5;
  lift.heldFor = 1;
  scene.Add({}, {AtStart({Event("Hold", {Value("targetid", 1), Value("p1f", -1), Value("ed", 3)}), Event("Release", {Value("targetid", 1), Value("ed", 6)})})});
  scene.Step(50);
  CHECK(Near(scene.Get(1).position, {0, 0, 0}) && scene.log.sounds[1] == 0);
  scene.Step(130); // 3 s: 2 of 4 s of its way
  const Vector there = scene.Get(1).position;
  CHECK(scene.log.sounds[1] >= 1 && Near(there[0], 20, 1));
  scene.Step(150);
  CHECK(Near(scene.Get(1).position, there, 0.6f) && scene.log.sounds[1] == 3);
  const Vector held = scene.Get(1).position;
  scene.Step(90); // released for 1 s
  CHECK(scene.log.sounds[1] == 4 && scene.Get(1).position[0] > held[0] + 5);
}

static void TestDrives() {
  for (const int perSecond : {60, 30, 144}) {
    Scene scene;
    // 1 spins, and 2 turns half as fast the other way; 3 goes up and down once in 4 s; 4 grows for a second only.
    scene.Add({}, {AtStart({Event("ChCh", {Value("tach", 10), Value("v", 90)}), Drive(2, 9, -0.5, 8, false)})});
    scene.Add({});
    scene.Add({0, 5, 0}, {AtStart({Drive(0, 1, 2, 2, true, {Value("ae", 1), Value("e1", 6), Value("e1m", 1), Value("e1p", 4)})})});
    scene.Add({}, {AtStart({Drive(0, 1, 0.01, 16, false, {Value("t", 1)})})});
    scene.Step(perSecond, perSecond);
    CHECK(Near(scene.Get(1).spin, {0, 90, 0}) && Near(scene.Get(1).degrees[1] * -0.5f, scene.Get(2).degrees[1], 1));
    CHECK(Near(scene.Get(3).position, {0, 7, 0}, 0.01f));
    scene.Step(perSecond * 2, perSecond);
    CHECK(Near(scene.Get(3).position, {0, 3, 0}, 0.01f));
    CHECK(Near(scene.Get(4).scale[0], 1.6f, 0.03f) && Near(scene.Get(4).scale[2], scene.Get(4).scale[0]));
  }
  Scene scene; // limits, and the end of a connection
  scene.Add({0, 0, 0}, {AtStart({Drive(0, 1, 1, 1, false, {Value("min", -3), Value("max", 3)}), Drive(0, 1, 1, 3, false),
                                 Event("DiscCh", {Value("ch", 3), Value("co", 1), Value("ed", 0.5)}), Drive(0, 22, 1, 1, false)})});
  scene.Step(60);
  CHECK(Near(scene.Get(1).position[0], 3) && scene.Get(1).position[2] > 25 && scene.Get(1).position[2] < 32);
}

// The button of a sundial has the controller: the stick turns the day, and the day turns the pointer.
static void TestSundial() {
  for (const int perSecond : {60, 30, 144}) {
    Scene scene;
    scene.Add({}, {AtStart({Event("Controller", {Value("targetid", 1), Value("tact", 1)}), Drive(0, 31, 0.002, 29, false), Drive(0, 36, 360, 8, true)})});
    scene.Add({}, {AtStart({Drive(0, 31, 0.5, 29, false)})}); // nobody controls this one
    scene.links = std::make_unique<LevelLinks>(scene.level);
    scene.links->SetStick(1, 0);
    float day = 0.5f;
    for (int i = 0; i < 2 * perSecond; ++i) {
      scene.links->Update(1 / static_cast<float>(perSecond), nullptr, day, scene.log);
      day = scene.links->TakeDay().value_or(day);
    }
    CHECK(Near(day, 0.74f, 0.01f) && Near(std::remainder(scene.Get(1).degrees[1] - 0.74f * 360, 360.0f), 0, 4));
    scene.links->SetStick(-1, 0);
    for (int i = 0; i < 7 * perSecond; ++i) { // through midnight
      scene.links->Update(1 / static_cast<float>(perSecond), nullptr, day, scene.log);
      day = scene.links->TakeDay().value_or(day);
    }
    CHECK(Near(day, 0.9f, 0.01f));
  }
}

static void TestFixed() {
  Scene scene;
  const auto weld = [](int to, int type, Parts more = {}) {
    Parts all{Value("targetid", to), Value("a", 0), Value("type", type)};
    all.insert(all.end(), more.begin(), more.end());
    return Event("MachConn", std::move(all));
  };
  scene.Add({10, 0, 0}, {AtStart({weld(2, 0), weld(3, 1), Event("ChCh", {Value("tach", 7), Value("v", 90), Value("ed", 0.1)}),
                                  Event("MachConn", {Value("targetid", 3), Value("a", 1), Value("ed", 1)}),
                                  Event("ChCh", {Value("tach", 0), Value("v", 0), Value("ed", 2)})})});
  scene.Add({12, 0, 0}, {AtStart({weld(4, 0)})}, {0, 30, 0}); // a chain
  scene.Add({10, 0, 2});
  scene.Add({13, 1, 0});
  scene.Add({}, {AtStart({weld(6, 0), Event("ChCh", {Value("tach", 10), Value("v", 90)})})}); // a circle must not hang
  scene.Add({1, 0, 0}, {AtStart({weld(5, 0)})});
  scene.Step(30);
  CHECK(Near(scene.Get(1).degrees, {0, 90, 0}, 0.01f) || scene.Get(1).degrees[1] == 90);
  CHECK(Near(scene.Get(2).position, {10, 0, -2}) && Near(scene.Get(2).degrees, {0, 120, 0}, 0.05f));
  CHECK(Near(scene.Get(3).position, {12, 0, 0}) && Near(scene.Get(3).degrees, {0, 0, 0}));
  CHECK(Near(scene.Get(4).position, {10, 1, -3}));
  scene.Step(120); // moves to x 0, without 3
  CHECK(Near(scene.Get(3).position, {12, 0, 0}) && Near(scene.Get(4).position, {0, 1, -3}, 0.01f));
}

static void TestMotions() {
  Scene scene;
  const auto move = [](int k, Parts more) {
    Parts all{Value("m", 2), Value("d", 1), Value("k", k)}; // this one, to the source
    all.insert(all.end(), more.begin(), more.end());
    return Event("Move", std::move(all));
  };
  scene.Add({0, 0, 0}, {AtStart({move(0, {Value("x", 4), Value("t", 2)})}), LinkOf(Cause("Name", {Words("name", "up")}), {move(0, {Value("y", 3)})})});
  scene.Add({0, 0, 0}, {AtStart({Event("Move", {Value("m", 2), Value("d", 0), Value("z", 9), Value("s", 3)}),
                                 Event("Turn", {Value("m", 2), Value("d", 0), Value("x", 100), Value("t", 1), Value("f", 1), Value("k", 0)}),
                                 Event("Name.", {Value("targetid", 1), Words("name", "up"), Value("ed", 3)})})});
  scene.Step(60);
  CHECK(Near(scene.Get(1).position, {2, 0, 0}, 0.05f) && Near(scene.Get(2).position, {0, 0, 3}, 0.06f));
  CHECK(Near(std::fabs(std::remainder(scene.Get(2).degrees[1] + 90, 360.0f)), 0, 3));
  scene.Step(240);
  CHECK(Near(scene.Get(1).position, {4, 3, 0}) && Near(scene.Get(2).position, {0, 0, 9}));
  CHECK(scene.links->CountActive() == 0);
}

// Something goes to where it points, or lets the other come.
static void TestMoveToFinger() {
  const auto run = [](int mover, int to) {
    auto scene = std::make_unique<Scene>();
    const auto later = LinkOf(Cause("Name", {Words("name", "go")}), {Event("Move", {Value("m", mover), Value("d", to), Value("k", 0), Value("x", 1)})});
    scene->Add({0, 0, 0}, {AtStart({Event("Finger", {Value("targetid", 2), Value("k", 0)}), Event("Name.", {Words("name", "go"), Value("ed", 0.5)})}), later});
    scene->Add({7, 1, 0}, {});
    scene->Step(60);
    return scene;
  };
  const auto goes = run(1, 5), calls = run(4, 2);
  CHECK(Near(goes->Get(1).position, {8, 1, 0}) && Near(goes->Get(2).position, {7, 1, 0}));
  CHECK(Near(calls->Get(1).position, {0, 0, 0}) && Near(calls->Get(2).position, {1, 0, 0}));
}

// The event "Vel.": it flies in an arc, and is at the place after the given time.
static void TestFlight() {
  Scene scene;
  auto type = std::make_shared<LinkedLevel::Type>(*scene.level.objects[0].type);
  type->gravity = 1;
  scene.level.objects[0].type = type;
  scene.Add({1, 2, 0}, {AtStart({Event("Vel.", {Value("ac", 2), Value("to", 0), Value("p", 1), Value("t", 2), Value("x", 5), Value("y", 2), Value("z", 4)})})});
  scene.Step(60);
  CHECK(Near(scene.Get(1).position, {3, 2 + 9.8f / 2, 2}, 0.2f));
  scene.Step(90);
  CHECK(Near(scene.Get(1).position, {5, 2, 4}) && scene.links->CountActive() == 0);
}

int main() {
  TestFlight();
  TestMoveToFinger();
  TestPath();
  TestReading();
  TestFollower();
  TestObjectOnPath();
  TestFacing();
  TestSoundOfSpeed();
  TestKindsOfSounds();
  TestHeld();
  TestDrives();
  TestSundial();
  TestFixed();
  TestMotions();
  return failures == 0 ? 0 : 1;
}
