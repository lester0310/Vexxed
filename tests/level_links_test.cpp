// Tests of what the objects of a level do when something happens, with links made here.
#include "game/level_links.hpp"
#include "game/level_stack.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static vexxed::TextPart NameTo(int id, const std::string& name, double delay = 0) {
  return Event("Name.", {Value("targetid", id), Words("name", name), Value("ed", delay)});
}
static vexxed::TextPart Heard(const std::string& name) { return Cause("Name", {Words("name", name)}); }
// An event that is easy to see: the output counts the sounds.
static vexxed::TextPart Sound(int id = 0) { return Event("Play sound", {Value("targetid", id)}); }

struct Log : LevelLinks::Output {
  std::map<std::size_t, int> sounds, shows, moves, removals;
  std::vector<std::string> modes;
  std::vector<std::string> modeAnimations;
  std::vector<std::pair<std::size_t, float>> hurtCreatures;
  std::vector<std::pair<std::size_t, Vector>> pushedCreatures;
  std::function<std::optional<Bump>(std::size_t, const Vector&, const Vector&, float)> onBump;
  std::vector<EffectStart> effects;
  std::vector<std::string> doors;
  std::vector<std::pair<std::string, std::size_t>> said;
  std::vector<std::string> vexxModes;
  int flashes = 0;
  Stuns stuns;
  Stuns CountStuns(std::size_t) override { return stuns; }
  void ShowChange(std::size_t object) override { ++shows[object]; }
  void Move(std::size_t object) override { ++moves[object]; }
  void Remove(std::size_t object) override { ++removals[object]; }
  void SetMode(std::size_t, const LinkedLevel::Mode& mode) override {
    modes.push_back(mode.name);
    modeAnimations.push_back(mode.animation);
  }
  void HurtCreature(std::size_t object, float amount) override { hurtCreatures.emplace_back(object, amount); }
  void PushCreature(std::size_t object, const Vector& speed) override { pushedCreatures.emplace_back(object, speed); }
  std::optional<Bump> FindBump(std::size_t object, const Vector& from, const Vector& way, float radius) override {
    return onBump ? onBump(object, from, way, radius) : std::nullopt;
  }
  void Say(std::size_t, const std::string& message, std::size_t subject) override { said.emplace_back(message, subject); }
  void ChangeVexx(const std::string& mode) override { vexxModes.push_back(mode); }
  void StartEffect(const EffectStart& start) override { effects.push_back(start); }
  void EndFollowing(std::size_t object) override { ended.push_back(object); }
  std::vector<std::size_t> ended;
  std::vector<float> health; // that links gave Vexx
  std::vector<float> backSpeed; // and his speed along his own third axis
  int floated = 0; // frames in which nothing pulled him down
  void OrderVexx(const VexxOrder& order) override {
    floated += order.floats ? 1 : 0;
    if (order.health)
      health.push_back(*order.health);
    if (order.speed[2])
      backSpeed.push_back(*order.speed[2]);
  }
  std::vector<EventKind> directed;
  std::function<void(std::size_t)> onDirect;
  void Direct(std::size_t object, const LinkEvent& event) override {
    directed.push_back(event.kind);
    if (onDirect)
      onDirect(object);
  }
  void PlaySound(std::size_t object, const LinkEvent&) override { ++sounds[object]; }
  void StartFlash(std::size_t, const LinkEvent&) override { ++flashes; }
  std::vector<std::size_t> becoming;
  void Become(std::size_t object, const std::shared_ptr<const LinkedLevel::Type>&) override { becoming.push_back(object); }
  void GoToLevel(const std::string& level, const std::string& entrance) override { doors.push_back(level + ">" + entrance); }
};

// A level whose objects have the numbers 1, 2, ... as names and Id
struct Scene {
  LinkedLevel level;
  Log log;
  std::unique_ptr<LevelLinks> links;
  LevelLinks::Visitor vexx;
  float day = 0.5f;

  Scene() { level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>(); }
  LinkedLevel::Object& Add(Parts own, const std::string& code = "Actor", LinkedLevel::Type type = {}) {
    LinkedLevel::Object& object = level.objects.emplace_back();
    type.code = code;
    object.type = std::make_shared<LinkedLevel::Type>(std::move(type));
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.name = std::to_string(object.id);
    object.links = ReadLinks(Group("actor", std::move(own)));
    return object;
  }
  void AddVexx() {
    Add({}).name = "Vexx";
    vexx.object = level.objects.size() - 1;
  }
  void Step(float seconds = 1 / 60.0f, int times = 1) {
    if (!links)
      links = std::make_unique<LevelLinks>(level);
    for (int i = 0; i < times; ++i)
      links->Update(seconds, vexx.object == LevelLinks::kNone ? nullptr : &vexx, day, log);
  }
  const LevelLinks::State& Get(std::size_t object) const { return links->Get(object); }
};

static void TestSetSolid() {
  Scene scene;
  scene.Add({});
  scene.Step();
  scene.links->SetSolid(1, false, scene.log);
  scene.links->SetSolid(1, false, scene.log); // nothing new
  CHECK(!scene.Get(1).IsSolid() && scene.log.shows[1] == 1);
  scene.links->SetSolid(1, true, scene.log);
  CHECK(scene.Get(1).IsSolid() && scene.log.shows[1] == 2);
}

// The original lets a link do to Vexx what it can do to any object; the port has a list. What the list leaves out must be reported,
// and not dropped in silence: that is how the setting "is a target" (0x40000) and the mode `idle` were lost.
static void TestMissingForVexx() {
  using namespace vexxed::output_channel;
  using Bits = LevelLinks::VexxBits;
  const auto set = [](std::uint32_t on, std::uint32_t off) {
    LinkEvent event;
    event.kind = EventKind::Set;
    event.parameters.values = {{"on", "", static_cast<double>(on)}, {"off", "", static_cast<double>(off)}};
    return event;
  };
  // rendered, collision, protected, never updates, is a target, falls, looks around; and 2 and 0x80000, which change nothing for him
  CHECK(Bits::kAll == (64u | 128u | 8192u | 16384u | 0x40000u | 4u | 0x2000000u | 2u | 0x80000u));
  for (std::uint32_t bit = 1; bit != 0; bit <<= 1) {
    const bool isDone = (Bits::kAll & bit) != 0;
    CHECK(LevelLinks::MissingForVexx(set(bit, 0)).empty() == isDone && LevelLinks::MissingForVexx(set(0, bit)).empty() == isDone);
  }
  CHECK(LevelLinks::MissingForVexx(set(Bits::kIsTarget | 0x100, 0)) == "Set: the settings 0x100"); // only what is missing
  CHECK(LevelLinks::MissingForVexx(set(0, 0)).empty());

  const auto channel = [](int number) {
    LinkEvent event;
    event.kind = EventKind::ChangeChannel;
    event.parameters.values = {{"tach", "", static_cast<double>(number - 1)}};
    return LevelLinks::MissingForVexx(event);
  };
  CHECK(channel(kX).empty() && channel(kHealth).empty() && channel(kSpeed).empty() && channel(kOpacity).empty() && channel(kMoveX + 2).empty());
  CHECK(channel(kScale).empty() && channel(kAngleX).empty() && channel(kAngleX + 2).empty()); // links shrink him and tip him over
  CHECK(!channel(kScaleX).empty() && !channel(kVolume).empty() && !channel(kAnimationSpeed).empty());

  // Every kind of event: either LevelLinks::ApplyToVexx does it, or it says that it does not. A new kind is in neither list by itself.
  const std::set<EventKind> done = {EventKind::Set, EventKind::ChangeChannel, EventKind::Hide, EventKind::Unhide, EventKind::TurnInvisible,
      EventKind::TurnVisible, EventKind::TurnOffCollision, EventKind::TurnOnCollision, EventKind::Hold, EventKind::Release};
  for (int kind = 1; kind <= static_cast<int>(EventKind::Checkpoint); ++kind) {
    LinkEvent event;
    event.kind = static_cast<EventKind>(kind);
    if (event.kind == EventKind::Set || event.kind == EventKind::ChangeChannel)
      continue; // above
    const std::string missing = LevelLinks::MissingForVexx(event);
    CHECK(missing.empty() == done.contains(event.kind));
    CHECK(missing.empty() || missing.ends_with(": the whole event"));
  }
  CHECK(NameOf(EventKind::Set) == "Set" && FindEvent(NameOf(EventKind::Hold)) == EventKind::Hold);
}

// Events that end the effects of an object, or change what Vexx can do
static void TestSmallEvents() {
  Scene scene;
  scene.AddVexx();
  scene.Add({LinkOf(Cause("Setup"), {Event("ParR", {Value("a", 0)}), Event("jacl", {Value("time", 3)}), Event("jtimer", {Value("k", 1), Value("a", 6)})})});
  scene.Step();
  CHECK(scene.log.ended == std::vector<std::size_t>{2});
  CHECK((scene.log.directed == std::vector{EventKind::VexxAirControlLock, EventKind::VexxTimer}));
}

// What an event orders tells the links something at once, as when a creature hits Vexx: those that wait still go on
static void TestAnswerDuringEvent() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("jacl", {Value("time", 3)}), Event("ParR", {Value("a", 0)})})});
  scene.log.onDirect = [&](std::size_t object) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::HitByCreature;
    scene.links->Tell(object, trigger, scene.log);
  };
  scene.Step();
  CHECK(scene.log.directed.size() == 1);
  CHECK(scene.log.ended == std::vector<std::size_t>{1});
}

// Creature code can be called while a link is still at work, and the rest of that work must still be heard and seen.
static void TestCreatureCodeDuringEvent() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("jacl", {Value("time", 3)}), Sound()})});
  scene.log.onDirect = [&](std::size_t) { scene.links->DamageInRadius({0, 0, 0}, 1, 1, scene.log); };
  scene.Step();
  CHECK(scene.log.directed.size() == 1);
  CHECK(scene.log.sounds[1] == 1);
}

static void TestSetupAndNames() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {NameTo(2, "go"), NameTo(2, "later", 0.5)})});
  scene.Add({LinkOf(Heard("go"), {Sound(), Event("SpawnParticle", {Words("name", "$\\Data\\Particle\\a.eff")}), Event("Nonsense"),
                                  Event("Camera", {Value("do", 1)}), NameTo(99, "nobody")}),
             LinkOf(Heard("later"), {Event("Remove")}), LinkOf(Heard("circle"), {NameTo(2, "circle")})});
  scene.Add({});
  scene.Step();
  CHECK(scene.log.sounds[2] == 1);
  CHECK(scene.log.effects.size() == 1 && scene.log.effects[0].target == 2);
  CHECK(scene.links->CountActive() == 1); // only the one with the event that waits
  scene.Step(0.1f, 6);
  CHECK(scene.log.removals[2] == 1 && scene.Get(2).isRemoved && !scene.Get(2).IsDrawn());
  CHECK(scene.log.sounds[2] == 1); // Setup comes only once
  CHECK(scene.links->CountActive() == 0);
}

static void TestRegions() {
  Scene scene;
  const auto links = [] { return Parts{LinkOf(Cause("Entered", {Value("types", 8)}), {Sound()}), LinkOf(Cause("Exited"), {Sound(1)})}; };
  scene.Add({});
  const auto place = [&](LinkedLevel::Object& object, Vector position, Vector degrees, Vector scale) {
    object.position = position;
    object.degrees = degrees;
    object.scale = scale;
    object.place = PlaceObject(position, degrees, scale);
  };
  place(scene.Add(links(), "BoxRegion"), {10, 0, 0}, {0, 90, 0}, {8, 2, 2}); // long along z
  place(scene.Add(links(), "SphereRegion"), {30, 0, 0}, {}, {4, 4, 4});
  place(scene.Add(links(), "CylinderRegion"), {50, 0, 0}, {}, {4, 2, 4});
  Parts more = links();
  more.push_back(LinkOf(Cause("Setup"), {Event("MergeRegion", {Value("targetid", 6), Value("type", 0)}),
                                         Event("MergeRegion", {Value("targetid", 7), Value("type", 1)})}));
  place(scene.Add(std::move(more), "BoxRegion"), {70, 0, 0}, {}, {2, 2, 2});
  place(scene.Add({}, "BoxRegion"), {80, 0, 0}, {}, {2, 2, 2});
  place(scene.Add({}, "BoxRegion"), {70.5f, 0, 0}, {}, {1, 2, 2});
  scene.AddVexx();
  const auto isInside = [&](std::size_t region, Vector point) {
    scene.vexx.middle = {0, 100, 0};
    scene.Step();
    const int before = scene.log.sounds[region], left = scene.log.sounds[1];
    scene.vexx.middle = point;
    scene.Step(1 / 60.0f, 3);
    const int entered = scene.log.sounds[region] - before;
    scene.vexx.middle = {0, 100, 0};
    scene.Step();
    CHECK(scene.log.sounds[1] - left == entered); // whoever came in also goes out
    return entered == 1;
  };
  CHECK(isInside(2, {10, 0, 3.9f}) && !isInside(2, {13, 0, 0}) && !isInside(2, {10, 1.1f, 0}));
  CHECK(isInside(3, {31.9f, 0, 0}) && !isInside(3, {31.5f, 1.5f, 0}));
  CHECK(isInside(4, {51.9f, 0.9f, 0}) && !isInside(4, {51.5f, 0, 1.5f}) && !isInside(4, {50, 1.1f, 0}));
  CHECK(isInside(5, {69.5f, 0, 0}) && isInside(5, {80, 0, 0}) && !isInside(5, {70.5f, 0, 0})); // with a part and a hole
  scene.vexx.passes = true; // he flies: no region notices him
  CHECK(!isInside(2, {10, 0, 3.9f}));
}

static void TestPushingRegions() {
  Scene scene;
  scene.Add({});
  const auto wind = [&](Parts links, float x, float speed) -> LinkedLevel::Object& {
    LinkedLevel::Object& object = scene.Add(std::move(links), "BoxRegion");
    object.position = {x, 0, 0};
    object.place = PlaceObject(object.position, {}, {2, 2, 2});
    object.region.linear.effect = RegionSettings::Effect::Movement;
    object.region.linear.strength = {speed, 0, 0};
    return object;
  };
  wind({LinkOf(Cause("Setup"), {Event("MergeRegion", {Value("targetid", 3), Value("type", 0)}),
                                       Event("MergeRegion", {Value("targetid", 7), Value("type", 1)})})}, 10, 1);
  wind({}, 20, 5); // a part of the first
  wind({}, 30, 7);
  wind({}, 30.5f, 2);
  wind({}, 40, 3).region.appliesTo = 32; // not for Vexx
  wind({}, 10.8f, 4); // a hole in the first
  scene.Step(1 / 60.0f, 2);
  const auto at = [&](float x) { return scene.links->PushAt({x, 0, 0}).movement[0]; };
  CHECK(at(0) == 0 && at(9.5f) == 1 && at(40) == 0);
  CHECK(at(20) == 1 && at(10.5f) == 0); // the first does it there too, and the part nothing itself
  CHECK(at(29.2f) == 7 && at(30) == 9);  // two at once
}

static void TestHiddenRegion() {
  Scene scene;
  scene.Add({LinkOf(Cause("Entered"), {Sound(), Event("Hide", {Value("t", 0.5)})})}, "BoxRegion");
  scene.AddVexx();
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && !scene.Get(1).IsActive());
  scene.Step(0.1f, 3);
  CHECK(scene.log.sounds[1] == 1);
  scene.Step(0.1f, 4); // it is back, and he is still inside
  CHECK(scene.log.sounds[1] == 2);
}

// A region that is off at the start waits for "Turn on".
static void TestRegionThatIsOff() {
  Scene scene;
  scene.Add({LinkOf(Cause("Entered"), {Sound()})}, "BoxRegion");
  scene.level.objects.back().isOn = false;
  scene.Add({LinkOf(Cause("Setup"), {Event("Turn on", {Value("targetid", 1), Value("ed", 0.35)})})});
  scene.AddVexx();
  scene.Step(0.1f, 3);
  CHECK(scene.log.sounds[1] == 0);
  scene.Step(0.1f, 3);
  CHECK(scene.log.sounds[1] == 1);
}

// Water waits for the camera, and not for Vexx.
static void TestCameraInRegion() {
  Scene scene;
  scene.Add({LinkOf(Cause("Entered", {Value("types", 0x1000)}), {Sound()}), LinkOf(Cause("Exited", {Value("types", 0x1000)}), {Event("Turn invisible")})}, "BoxRegion");
  scene.AddVexx();
  scene.vexx.eye = Vector{0, 0, 9};
  scene.Step();
  CHECK(scene.log.sounds[1] == 0);
  scene.vexx.eye = Vector{0, 0, 0};
  scene.Step();
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && scene.Get(1).IsDrawn());
  scene.vexx.eye = Vector{0, 0, 9};
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && !scene.Get(1).IsDrawn());
}

// A lake has the shape of its mesh. The camera dives into it, and a rock falls into it.
static void TestLake() {
  auto lake = std::make_shared<CollisionMesh>(); // a surface at height 0, and a bottom at -2 that is seen from below
  const auto add = [&](const std::array<Vector, 4>& corners, const Vector& normal) {
    const auto first = static_cast<std::uint32_t>(lake->corners.size());
    lake->corners.insert(lake->corners.end(), corners.begin(), corners.end());
    for (const std::array<std::uint32_t, 3>& face : {std::array{first, first + 1, first + 2}, std::array{first, first + 2, first + 3}}) {
      lake->faceLists.push_back(static_cast<std::uint32_t>(lake->faces.size()));
      lake->faces.push_back({face, normal, 0});
    }
  };
  add({Vector{-1, 0, -1}, Vector{-1, 0, 1}, Vector{1, 0, 1}, Vector{1, 0, -1}}, {0, 1, 0});
  add({Vector{-1, -2, -1}, Vector{1, -2, -1}, Vector{1, -2, 1}, Vector{-1, -2, 1}}, {0, -1, 0});
  lake->nodes = {{{-1, -2, -1}, {1, 0, 1}, {}, 0, static_cast<std::uint32_t>(lake->faces.size())}};

  Scene scene;
  scene.Add({LinkOf(Cause("Entered", {Value("types", 0x1000)}), {Sound()}), LinkOf(Cause("Exited", {Value("types", 0x1000)}), {Event("Turn invisible")})}, "ComplexRegion");
  scene.AddVexx();
  scene.vexx.eye = Vector{0, -1, 0};
  scene.Step();
  CHECK(scene.log.sounds[1] == 0); // nobody has given its shape yet
  scene.links->SetRegionMesh(1, lake);
  scene.Step();
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && scene.Get(1).IsDrawn());
  scene.vexx.eye = Vector{0, 0.4f, 0}; // a box would still have it
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && !scene.Get(1).IsDrawn());
}

// Leaves fly to the side to which he runs, and somebody only talks to him if he looks there.
static void TestAskingVexx() {
  const auto ask = [](int channel, int test, double low, double high) {
    return Event("lc_ch", {Value("lcg", 1), Value("lct", 2), Value("ch", channel), Value("c", test), Value("v1", low), Value("v2", high)});
  };
  const auto runs = [&](vexxed::TextPart question, const Vector& velocity, float yaw) {
    Scene scene;
    scene.Add({LinkOf(Cause("Entered", {Value("types", 8)}), {std::move(question), Sound()})}, "BoxRegion");
    scene.AddVexx();
    scene.vexx.middle = {0, 0, 9};
    scene.Step();
    scene.vexx.middle = {};
    scene.vexx.velocity = velocity;
    scene.vexx.place = Matrix{{{std::cos(yaw), 0, std::sin(yaw), 0}, {0, 1, 0, 0}, {-std::sin(yaw), 0, std::cos(yaw), 0}}};
    scene.Step();
    return scene.log.sounds[1] == 1;
  };
  CHECK(runs(ask(24, 4, 4, 0), {0, 0, 5}, 0) && !runs(ask(24, 4, 4, 0), {5, 0, 3}, 0) && !runs(ask(24, 4, 4, 0), {0, 0, -5}, 0));
  CHECK(runs(ask(22, 2, -4, 0), {-5, 0, 0}, 0) && !runs(ask(22, 2, -4, 0), {5, 0, 0}, 0));
  CHECK(runs(ask(9, 6, 90, 270), {}, 2) && !runs(ask(9, 6, 90, 270), {}, 1) && runs(ask(9, 6, -90, 90), {}, -1) && !runs(ask(9, 6, -90, 90), {}, 3));
}

// A platform makes its sound when he steps on it, unless it is higher than at first.
static void TestAskingWhereItIs() {
  for (const float moved : {-1.0f, 1.0f}) {
    Scene scene;
    scene.Add({LinkOf(Cause("Entered", {Value("types", 8)}), {Event("lc_ch", {Value("lcg", 1), Value("ch", 6), Value("c", 3)}), Sound()}),
               LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 1), Value("v", moved), Value("app", 1)})})}, "BoxRegion").scale = {4, 4, 4};
    scene.AddVexx();
    scene.vexx.middle = {0, 0, 9};
    scene.Step(0.1f, 3);
    scene.vexx.middle = {};
    scene.Step();
    CHECK(scene.log.sounds[1] == (moved < 0 ? 1 : 0));
  }
}

// A link can ask for the own value of another object.
static void TestAskingAnother() {
  Scene scene;
  scene.Add({LinkOf(Cause("Entered", {Value("types", 8)}), {Event("lc_iv", {Value("targetid", 2), Value("lcg", 1), Value("c", 0), Value("v1", 7)}), Sound()})}, "BoxRegion");
  scene.Add({LinkOf(Cause("Setup"), {Event("InstV.", {Value("v", 7)})})});
  scene.AddVexx();
  scene.vexx.middle = {0, 0, 9};
  scene.Step(0.1f, 2);
  scene.vexx.middle = {};
  scene.Step();
  CHECK(scene.log.sounds[1] == 1);
}

// A ring of a bouncer jumps up along its wire, falls back faster than other things and stays at the end.
static void TestRingOnWire() {
  using vexxed::LevelPath;
  Scene scene;
  std::vector<LevelPath::Point> points(2);
  points[0].position = {0, 1, 0};
  points[1].position = {0, 9, 0};
  points[1].duration = 1;
  scene.level.paths.push_back(LevelPath("", 9, LevelPath::Type::Once, true, false, points));
  scene.Add({LinkOf(Cause("Entered", {Value("types", 8)}), {Event("ChCh", {Value("targetid", 2), Value("tach", 19), Value("v", 18)})})}, "BoxRegion");
  vexxed::LinkedLevel::Object& ring = scene.Add({});
  ring.slide.pathId = 9;
  ring.slide.isWire = true;
  ring.slide.gravity = 6;
  scene.AddVexx();
  scene.vexx.middle = {0, 0, 9};
  scene.Step(0.02f, 10);
  const auto height = [&] { return scene.Get(2).position[1]; };
  CHECK(std::fabs(height() - 1) < 0.01f); // it has not fallen out of its wire
  scene.vexx.middle = {};
  float highest = 0;
  for (int i = 0; i < 50; ++i) {
    scene.Step(0.02f, 1);
    highest = std::max(highest, height());
  }
  CHECK(highest > 3 && highest < 4.2f); // 18 * 18 / (2 * 9.8 * 6) = 2.8 metres
  CHECK(std::fabs(height() - 1) < 0.01f && scene.Get(2).speed == Vector{});
}

// The camera comes out of one water. Its links end what it looks like under water only if it is not in another one.
static void TestCameraLeavesWater() {
  for (const bool isInOther : {false, true}) {
    Scene scene;
    Parts ground = {Value("lcg", 1), Value("lct", 3), Value("an", 0), Value("al", 0), Value("ne", 4)};
    scene.Add({LinkOf(Cause("Exited", {Value("types", 0x1000)}), {Event("lc_grnd", std::move(ground)), Sound()})}, "BoxRegion");
    scene.AddVexx();
    scene.vexx.eye = Vector{0, 0, 0};
    scene.Step();
    scene.links->SetWaterTest([&](const Vector& place) { return std::fabs(place[2]) < 0.5f || isInOther; });
    scene.Step();
    scene.vexx.eye = Vector{0, 0, 9};
    scene.Step();
    CHECK(scene.log.sounds[1] == (isInOther ? 0 : 1));
  }
  const auto isWater = [](const Vector& place) { return place[1] < 0; };
  CHECK(LevelLinks::Touches(true, {0, 1, 0}, isWater) == 1 && LevelLinks::Touches(true, {0, -1, 0}, isWater) == 5);
  CHECK(LevelLinks::Touches(false, {0, -0.1f, 0}, isWater) == 12 && LevelLinks::Touches(true, {0, -1, 0}, nullptr) == 1);
}

// Scenes with a double of Vexx hide him, and show him at their end.
static void TestShowingVexx() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("Turn invisible", {Value("es", 2)}), Event("Turn visible", {Value("es", 2), Value("ed", 0.35)})})});
  scene.AddVexx();
  scene.Step();
  CHECK(!scene.Get(scene.vexx.object).isRendered);
  scene.Step(0.1f, 5);
  CHECK(scene.Get(scene.vexx.object).isRendered);
}

// Links make Vexx smaller and tip him over, as any object (the channels 16, 7 and 9), and the setting 4 lets him fall or not.
// The player only says where he is and where he looks, so the rest stays as the link left it.
// CActor::Turn: a door that nothing can move takes who is in its way along 2 - fraction of its turn, around its own middle.
static void TestTurnAlong() {
  using namespace vector_math;
  const float quarter = 3.14159265f / 2, step = quarter / 6;
  Matrix before = kNoChange;
  before[0][3] = 5, before[2][3] = 3; // the hinge
  const auto turnOf = [&](float angle) { // about the hinge, seen from above
    Matrix turn = {{{std::cos(angle), 0, std::sin(angle), 0}, {0, 1, 0, 0}, {-std::sin(angle), 0, std::cos(angle), 0}}};
    const Vector turned = Rotate(turn, {5, 0, 3});
    turn[0][3] = 5 - turned[0], turn[2][3] = 3 - turned[2];
    return turn;
  };
  const auto along = TurnAlong(LinkedLevel::kImmovable, before, turnOf(step), 0.5f);
  CHECK(along.has_value());
  if (along) {
    const Vector he = {6, 1, 3}, expected = Transform(turnOf(step * 1.5f), he), got = Transform(*along, he);
    CHECK(Length(got - expected) < 0.001f && Length(got - he) > 0.3f);
    CHECK(Length(Transform(*along, {5, 0, 3}) - Vector{5, 0, 3}) < 0.0001f);
  }
  CHECK(!TurnAlong(10, before, turnOf(step), 0.5f)); // what he can push stops at him instead
  Matrix slid = kNoChange;
  slid[0][3] = 0.2f;
  CHECK(!TurnAlong(LinkedLevel::kImmovable, before, slid, 0.5f)); // MoveWithoutStepping has no such rule
  CHECK(!TurnAlong(LinkedLevel::kImmovable, before, kNoChange, 0.5f));
}

static void TestSizeAndLeanOfVexx() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("es", 2), Value("tach", 15), Value("v", 0.01)}),
                                     Event("ChCh", {Value("es", 2), Value("tach", 6), Value("v", -130)}),
                                     Event("Set", {Value("es", 2), Value("on", 0), Value("off", 4)}),
                                     Event("Set", {Value("es", 2), Value("on", 4), Value("off", 0), Value("ed", 0.5)})})});
  scene.AddVexx();
  scene.Step(1 / 60.0f, 6);
  const auto& vexx = scene.Get(scene.vexx.object);
  CHECK(Near(vexx.scale[0], 0.01f) && Near(vexx.scale[1], 0.01f) && Near(vexx.degrees[0], -130) && vexx.degrees[2] == 0);
  CHECK(scene.log.floated == 6); // every frame, until a link gives the setting back
  scene.Step(0.1f, 6);
  const int before = scene.log.floated;
  scene.Step(0.1f, 3);
  CHECK(scene.log.floated == before && before < 12);

  // His bones: a point 1 above his place is 0.01 away afterwards, tipped by 130 degrees, and a Vexx as usual is not touched.
  LevelLinks::State state;
  state.position = {5, 0, 0};
  std::vector<Matrix> bones{Matrix{{{1, 0, 0, 5}, {0, 1, 0, 1}, {0, 0, 1, 0}}}};
  LeanAndSize(state, bones);
  CHECK(bones[0][1][3] == 1 && bones[0][0][0] == 1);
  state.scale = {0.01f, 0.01f, 0.01f};
  state.degrees = {-130, 0, 0};
  LeanAndSize(state, bones);
  const float far = std::hypot(bones[0][0][3] - 5, bones[0][1][3], bones[0][2][3]);
  CHECK(std::fabs(far - 0.01f) < 0.0001f && bones[0][1][3] < 0 && Near(bones[0][0][3], 5));
}

// When a link sets the time, the clock goes there minute by minute (CLevel::SetTimeOfDay), so the links hear of a time of the day
// that the jump passes over: from 6 to 17 o'clock, the hour after noon begins and ends.
static void TestDaySetByLink() {
  Scene scene;
  scene.day = 6 / 24.0f;
  scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 28), Value("v", 17 / 24.0), Value("ed", 0.1)})}),
             LinkOf(Cause("Todr", {Value("d", -1), Value("h", 12), Value("hc", 1)}), {Sound()}),
             LinkOf(Cause("Todr", {Value("c", 8), Value("d", -1), Value("h", 12), Value("hc", 1)}), {Sound(2)})});
  scene.Add({});
  scene.AddVexx();
  scene.Step();
  CHECK(scene.log.sounds[1] == 0 && scene.log.sounds[2] == 0);
  for (int i = 0; i < 12; ++i) {
    scene.Step();
    scene.day = scene.links->TakeDay().value_or(scene.day);
  }
  CHECK(Near(scene.day, 17 / 24.0f));
  CHECK(scene.log.sounds[1] == 1 && scene.log.sounds[2] == 1);
  // As time goes by on its own, a frame is one step, however many minutes it has.
  scene.day = 11 / 24.0f;
  scene.Step();
  scene.day = 14 / 24.0f;
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && scene.log.sounds[2] == 1);
}

// While he is hidden, as inside of the ball of fire that carries him in Dragonsreach, the player does not move him.
static void TestHiddenVexx() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("Hide", {Value("es", 2), Value("t", -1)}), Event("Unhide", {Value("es", 2), Value("ed", 0.35)})})});
  scene.AddVexx();
  scene.Step();
  CHECK(!scene.links->VexxListens());
  scene.Step(0.1f, 5);
  CHECK(scene.links->VexxListens());

  // The setting HIDE does the same from the beginning.
  Scene hidden;
  hidden.Add({LinkOf(Cause("Setup"), {Event("Unhide", {Value("es", 2), Value("ed", 0.35)})})});
  hidden.AddVexx();
  hidden.level.objects.back().hiddenFor = -1;
  hidden.Step();
  CHECK(!hidden.links->VexxListens() && !hidden.Get(hidden.vexx.object).isRendered);
  hidden.Step(0.1f, 5);
  CHECK(hidden.links->VexxListens() && hidden.Get(hidden.vexx.object).IsDrawn());
}

static void TestTouches() {
  Scene scene;
  LinkedLevel::Type platform;
  platform.kinds = 257;
  const Parts parts = {LinkOf(Cause("Collided", {Value("many", 4)}), {Event("CounterE", {Value("a", 1), Value("v", 1)})}),
                       LinkOf(Cause("Embarked by"), {Sound()}), LinkOf(Cause("Disembarked by"), {Event("Turn invisible")})};
  platform.counters = 1;
  scene.Add(parts, "Actor", platform);
  platform.kinds = 1;
  scene.Add(parts, "Actor", platform); // nothing stands on such a thing
  scene.AddVexx();
  scene.Step();
  scene.vexx.touches = {{1, 4}, {2, 8}};
  scene.vexx.ground = 1;
  scene.Step();
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && scene.Get(1).IsDrawn());
  scene.vexx.touches.clear();
  scene.vexx.ground = 2;
  scene.Step();
  CHECK(!scene.Get(1).IsDrawn() && scene.Get(1).IsSolid() && scene.log.sounds[2] == 0);
  scene.vexx.ground = LevelLinks::kNone;
  scene.Step();
  CHECK(scene.Get(2).IsDrawn());
  CHECK(LevelLinks::FeelsTouch(scene.level.objects[1]) && !LevelLinks::FeelsTouch(scene.level.objects[3]));
}

static void TestCountersAndTimers() {
  Scene scene;
  LinkedLevel::Type type;
  type.counters = 2;
  const auto count = [](int action, int value) { return Event("CounterE", {Value("n", 2), Value("a", action - 1), Value("v", value)}); };
  const auto counted = [](int value) { return Cause("Counter", {Value("n", 2), Value("c", 0), Value("v", value)}); };
  scene.Add({LinkOf(Cause("Setup"), {count(1, 5)}), LinkOf(counted(5), {Event("Timer", {Value("t", 0.5)})}),
             LinkOf(Cause("Timer expired"), {count(2, 1), count(6, 0)}), LinkOf(counted(6), {Sound(), Event("Turn off")}),
             LinkOf(Cause("Turned off"), {count(1, 9), Event("Turn off"), Event("Turn on")}), LinkOf(counted(9), {Event("Remove")}),
             LinkOf(Cause("Turned on"), {count(1, 7)}), LinkOf(counted(7), {Event("Unhide", {Value("targetid", 2)})})},
            "Actor", type);
  scene.Add({}).hiddenFor = -1;
  scene.Step(0.1f, 4);
  CHECK(scene.log.sounds[1] == 0 && !scene.Get(2).IsActive());
  scene.Step(0.1f, 2);
  // While it is off, its counters hold: setting one to 9 only tells once more that it is 6.
  CHECK(scene.log.sounds[1] == 2 && !scene.Get(1).isRemoved);
  CHECK(scene.Get(2).IsActive() && scene.log.shows[2] == 1);
  CHECK(LevelLinks::FindShownLater(scene.level) == std::vector<bool>({false, false, true}));
}

// "Set" with the bit 16384: the object stands still, and what it had begun goes on later.
static void TestStandingStill() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("Timer", {Value("t", 0.5)})}), LinkOf(Cause("Timer expired"), {Sound()})});
  scene.Add({LinkOf(Cause("Setup"), {Event("Set", {Value("targetid", 1), Value("on", 16384)}), Event("Set", {Value("targetid", 1), Value("ed", 2), Value("off", 16384)}),
                                     Event("Set", {Value("targetid", 3), Value("off", 16384)})})});
  scene.Add({}).isUpdated = false;
  scene.Step(0.1f, 15);
  CHECK(!scene.Get(1).isUpdated && scene.log.sounds[1] == 0 && scene.Get(3).isUpdated);
  scene.Step(0.1f, 4);
  CHECK(scene.log.sounds[1] == 0);
  scene.Step(0.1f, 8);
  CHECK(scene.Get(1).isUpdated && scene.log.sounds[1] == 1);
}

static void TestHistoryAndConditions() {
  Scene scene;
  const auto hist = [](int item) { return Event("Hist", {Words("hstf", "$\\Data\\History\\Game.hst"), Value("itm", item), Value("val", 2)}); };
  const auto changed = [](int item) { return Cause("History", {Words("hstf", "$/data/history/game.HST"), Value("itm", item), Value("val", 2)}); };
  const auto is = [](int value) {
    return Event("lc_hist", {Words("h", "$\\Data\\History\\Game.hst"), Value("n", 3), Value("c", 0), Value("v1", value)});
  };
  scene.Add({LinkOf(Cause("Setup"), {is(0), Sound(), hist(3)}), LinkOf(changed(3), {is(2), Sound()}), LinkOf(changed(4), {Sound(2)}),
             LinkOf(Cause("Todr", {Value("c", 1), Value("d", -1), Value("h", 21), Value("hc", 6)}), {Sound(2)}),
             LinkOf(Cause("Todr", {Value("d", -1), Value("h", 21), Value("hc", 6)}), {Sound()}), // without "C": when the night begins
             LinkOf(Cause("Todr", {Value("c", 0), Value("d", -1), Value("h", 21), Value("hc", 6)}), {Sound()}), // 0 stands for 20
             LinkOf(Heard("night"), {Event("lc_tod", {Value("c", 0), Words("t1", "T21:30"), Words("t2", "T03:30")}), Event("Hide")}),
             LinkOf(Cause("Level.", {Value("an", 1024)}), {NameTo(1, "night")})});
  scene.Add({});
  scene.AddVexx();
  scene.Step();
  CHECK(scene.log.sounds[1] == 2 && scene.log.sounds[2] == 0);
  const int before = scene.log.sounds[1];
  scene.day = 22 / 24.0f;
  scene.Step();
  CHECK(scene.log.sounds[2] == 1 && scene.Get(1).IsActive());
  CHECK(scene.log.sounds[1] == before + 2);
  scene.day = 1 / 24.0f; // after midnight: still the same night
  scene.Step(); // now the camera is there
  CHECK(scene.log.sounds[2] == 1 && !scene.Get(1).IsActive());
}

static void TestEndsOfSounds() {
  Scene scene;
  scene.Add({LinkOf(Cause("Sound", {Value("a", 0), Value("lg", 0), Value("sc", 0)}), {Sound()}),
             LinkOf(Cause("Sound", {Value("a", 0), Value("lg", 1), Value("sc", 3)}), {Sound(2)}),
             LinkOf(Cause("Tod", {Value("d", -1), Value("h", 20), Value("m", 29)}), {Sound(3)})});
  scene.Add({});
  scene.Add({});
  scene.AddVexx();
  scene.Step();
  scene.links->EndSound(2, 1, 0, scene.log);
  scene.links->EndSound(1, 2, 0, scene.log);
  CHECK(scene.log.sounds[1] == 0);
  scene.links->EndSound(1, 1, 0, scene.log);
  CHECK(scene.log.sounds[1] == 1 && scene.log.sounds[2] == 0);
  scene.links->EndSound(2, 4, 1, scene.log); // the level's: all hear it
  CHECK(scene.log.sounds[2] == 1);
  scene.day = (20 * 60 + 28.5f) / 1440;
  scene.Step();
  CHECK(scene.log.sounds[3] == 0);
  scene.day = (20 * 60 + 29.5f) / 1440;
  scene.Step();
  scene.Step();
  CHECK(scene.log.sounds[3] == 1);
}

// While he is made of stone, his own links keep a 1 in the saved game, and the crystal in Dragonsreach breaks when he runs into it.
static void TestEventsOfHisModes() {
  Scene scene;
  scene.Add({LinkOf(Cause("Collided", {Value("types", 8)}),
                    {Event("lc_hist", {Value("lcg", 1), Words("h", "$\\Data\\History\\Game.hst"), Value("n", 49), Value("v1", 1)}), Event("Remove")})});
  scene.AddVexx();
  scene.vexx.touches = {{1, 0}};
  scene.Step(1 / 60.0f, 2);
  CHECK(!scene.Get(1).isRemoved);
  LinkEvent event;
  event.kind = EventKind::History;
  event.parameters = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("Hist", {Words("hstf", "$\\Data\\History\\Game.hst"),
                                                                                     Value("itm", 49), Value("val", 1)})})})).All()[0].events[0].parameters;
  scene.links->HappenToVexx(event, scene.log);
  CHECK(scene.links->Saved("data\\history\\game.hst", 49) == 1);
  scene.Step();
  CHECK(scene.Get(1).isRemoved);
}

// The shock wave of a Boulder Dasher hurts him only if he stands on the ground.
static void TestGroundCondition() {
  Scene scene;
  const auto onGround = Event("lc_grnd", {Value("lcg", 1), Value("lct", 2), Value("an", 1)});
  scene.Add({LinkOf(Heard("wave"), {onGround, Sound()}), LinkOf(Cause("Setup"), {NameTo(1, "wave"), Event("Timer", {Value("t", 0.5)})}),
             LinkOf(Cause("Timer expired"), {NameTo(1, "wave")})});
  scene.AddVexx();
  scene.Step(0.05f, 6);
  CHECK(scene.log.sounds[1] == 0);
  scene.vexx.isOnGround = true;
  scene.Step(0.05f, 8);
  CHECK(scene.log.sounds[1] == 1);
}

// A creature dies, and its links say that it comes back.
static void TestComingBack() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Sound()}), LinkOf(Cause("Died"), {Event("Turn invisible"), Event("jcrespawn.", {Value("f", 3)})})});
  scene.Step();
  LinkTrigger died;
  died.kind = CauseKind::Died;
  scene.links->Tell(1, died, scene.log);
  scene.links->RemoveCreature(1, scene.log);
  CHECK(scene.log.becoming == std::vector<std::size_t>{1} && !scene.Get(1).IsActive() && scene.log.sounds[1] == 1);
  scene.Step();
  scene.links->Renew(1, scene.log);
  CHECK(scene.Get(1).IsDrawn() && scene.log.sounds[1] == 2);
}

static void TestChannels() {
  Scene scene;
  const auto change = [](int channel, double value, double time, int kind = 0, int curve = 0) {
    return Event("ChCh", {Value("tach", channel - 1), Value("app", kind), Value("v", value), Value("time", time), Value("c", curve)});
  };
  scene.Add({LinkOf(Cause("Setup"), {change(2, 3, 1), change(8, 350, 1), change(18, 0, 0.5)})});
  scene.Add({LinkOf(Cause("Setup"), {change(5, 2, 0, 1), change(1, 4, 1, 1, 1), change(16, 3, 0), change(11, 90, 0), change(99, 1, 1)})});
  scene.level.objects[1].position = {0, 1, 0};
  scene.Step(0.25f);
  scene.Step(0.25f);
  CHECK(Near(scene.Get(1).position[1], 2) && Near(scene.Get(1).place[1][3], 2));
  CHECK(Near(scene.Get(1).degrees[1], -5)); // the short way
  CHECK(!scene.Get(1).IsDrawn() && scene.log.shows[1] >= 1);
  CHECK(Near(scene.Get(2).position[1], 2) && Near(scene.Get(2).position[0], 2) && Near(scene.Get(2).place[1][1], 3));
  CHECK(Near(scene.Get(2).degrees[1], 45));
  scene.Step(0.25f, 4);
  CHECK(Near(scene.Get(1).position[1], 3) && Near(scene.Get(1).degrees[1], 350) && Near(scene.Get(2).position[0], 4));
  CHECK(scene.links->CountActive() == 1); // the one that turns
}

// SetMovementTowards and TurnTo: a link that moves or turns an object does nothing while it is held. The crates of the Podling Garden
// stop this way, however long Vexx pushes. Its size may still change, and it moves on after Release.
static void TestHeldObjectsStay() {
  Scene scene;
  const auto change = [](int channel, double value, double time, double delay) {
    return Event("ChCh", {Value("tach", channel - 1), Value("app", 1), Value("v", value), Value("time", time), Value("ed", delay)});
  };
  scene.Add({LinkOf(Cause("Setup"), {change(1, 4, 1, 0), Event("Hold", {Value("p1f", -1), Value("ed", 0.5)}), change(6, 2, 0, 1), change(8, 90, 0, 1),
                                     change(55, 3, 0, 1), change(16, 1, 0, 1), Event("Release", {Value("ed", 2)}), change(6, 2, 0, 2.5)})});
  scene.Step(0.25f, 6);
  const float stopped = scene.Get(1).position[0];
  CHECK(stopped > 1 && stopped < 3.5f);
  CHECK(Near(scene.Get(1).position[1], 0) && Near(scene.Get(1).position[2], 0) && Near(scene.Get(1).degrees[1], 0));
  CHECK(Near(scene.Get(1).scale[0], 2));
  scene.Step(0.25f, 6);
  CHECK(Near(scene.Get(1).position[2], 2) && Near(scene.Get(1).position[0], stopped));
}

// What a link makes can begin held, such as the rotten tile of the small game: it falls once its own link releases it, each time anew.
static void TestHeldSpares() {
  Scene scene;
  LinkedLevel::Type rotten;
  rotten.file = "data\\rotten.atr";
  rotten.gravity = 0.5f;
  const auto make = [](double delay) { return Event("SpawnActor", {Words("actor", "$\\Data\\Rotten.atr"), Value("ed", delay)}); };
  scene.Add({LinkOf(Cause("Setup"), {make(0), make(2)})});
  scene.Add({LinkOf(Cause("Setup"), {Event("Release", {Value("ed", 0.3)}), Event("Remove", {Value("ed", 1)})})}, "Actor", rotten).isSpare = true;
  scene.level.objects.back().heldFor = -1;
  for (int round = 0; round < 2; ++round) {
    scene.Step(0.05f, 4);
    CHECK(scene.Get(2).IsActive() && scene.Get(2).position[1] == 0);
    scene.Step(0.05f, 10);
    CHECK(scene.Get(2).position[1] < -0.1f);
    scene.Step(0.05f, 26);
  }
}

// A link that brings the speed of Vexx along one of his own axes to a value in some time begins at the speed that he has. His
// slash against a wall does this: it takes his speed forward to 0 in 0.2 seconds, slowly at first.
static void TestOwnSpeedOfVexx() {
  Scene scene;
  scene.AddVexx();
  scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("targetid", 1), Value("tach", 23), Value("v", 0), Value("time", 0.2), Value("c", 2)})})});
  scene.vexx.velocity = {0, 0, -4};
  scene.Step(0.05f);
  CHECK(scene.log.backSpeed.size() == 1 && Near(scene.log.backSpeed[0], -4 * (1 - 0.25f * 0.25f)));
  scene.Step(0.05f, 3);
  CHECK(scene.log.backSpeed.size() == 4 && Near(scene.log.backSpeed[1], -3) && Near(scene.log.backSpeed[3], 0));
}

// Only what is made to carry takes Vexx along, and only where it is flat enough under his feet.
static void TestWhatCarriesVexx() {
  CHECK(LevelLinks::CarriesVexx(256, 1) && LevelLinks::CarriesVexx(256 | 1, 0.61f));
  CHECK(!LevelLinks::CarriesVexx(256, 0.59f)); // the original wants more than 0.6, the port took 0.5
  CHECK(!LevelLinks::CarriesVexx(1, 1) && !LevelLinks::CarriesVexx(0, 1)); // a thing that only moves
  CHECK(!LevelLinks::CarriesVexx(256 | 2, 1)); // the level itself
}

static void TestModes() {
  Scene scene;
  LinkedLevel::Type type;
  type.isCharacter = true;
  type.modes = {{"sleep", "s.jan"}, {"idle", "i.jan"}, {"wave", "w.jan"}};
  Parts timed = {Words("link_lists", "")};
  scene.Add({LinkOf(Heard("hello"), {Event("Change mode", {Words("old", "idle"), Words("new", "WAVE")}), Event("Change mode", {Words("new", "fly")})}),
             LinkOf(Cause("ModeChange", {Words("new", "wave")}), {Sound()}), LinkOf(Cause("Setup"), {NameTo(1, "hello"), NameTo(1, "hello")})},
            "Creature", type);
  CHECK(LevelLinks::FindModeChanges(scene.level) == std::vector<bool>({false, true}));
  scene.Step();
  CHECK(scene.log.modes == std::vector<std::string>({"wave"}) && scene.log.sounds[1] == 1 && scene.Get(1).mode == "wave");
}

static void TestReset() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 0), Value("v", 5)}), Event("Hide"), Event("Reset", {Value("targetid", 2)})}),
             LinkOf(Cause("Was reset"), {Sound()})});
  scene.Add({LinkOf(Cause("Was reset"), {Event("Reset", {Value("targetid", 1)})})});
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && scene.Get(1).IsActive() && Near(scene.Get(1).position[0], 0));
}

// The Sumo is put back like this, with several events after the same delay. Its ring counts its size from what it was.
static void TestResetGoesOn() {
  Scene scene;
  scene.Add({LinkOf(Heard("reset"), {Event("Reset", {Value("ed", 0.5)}), Event("Timer", {Value("ed", 0.5), Value("t", 0.5)})}),
             LinkOf(Cause("Timer expired"), {Sound()})});
  auto& ring = scene.Add({LinkOf(Cause("Setup"), {NameTo(1, "reset"), Event("ChCh", {Value("ed", 0.5), Value("tach", 15), Value("v", 0.5)})}),
                          LinkOf(Cause("Exited"), {Sound()})}, "CylinderRegion");
  ring.scale = {40, 40, 40};
  ring.place = PlaceObject(ring.position, ring.degrees, ring.scale);
  scene.AddVexx();
  scene.vexx.middle = {15, 0, 0};
  scene.Step(0.1f);
  CHECK(scene.log.sounds[2] == 0);
  for (int i = 0; i < 7; ++i)
    scene.Step(0.1f);
  CHECK(Near(scene.Get(2).scale[0], 20));
  CHECK(scene.log.sounds[2] == 1 && scene.log.sounds[1] == 0);
  for (int i = 0; i < 5; ++i)
    scene.Step(0.1f);
  CHECK(scene.log.sounds[1] == 1);
}

// The Sumo in Timberdale begins another round only while Vexx lives, and kills him after the third one.
static void TestVexxHealth() {
  Scene scene;
  scene.Add({LinkOf(Heard("ask"), {Event("lc_ch", {Value("lct", 2), Value("ch", 60), Value("c", 1)}), Sound()}),
             LinkOf(Heard("kill"), {Event("ChCh", {Value("es", 2), Value("tach", 51), Value("v", 0)})})});
  scene.AddVexx();
  scene.Step();
  LinkTrigger name;
  name.kind = CauseKind::Name;
  const auto tell = [&](const char* text) {
    name.name = text;
    scene.links->Tell(1, name, scene.log);
    scene.Step();
  };
  tell("ask");
  CHECK(scene.log.sounds[1] == 1 && scene.log.health.empty());
  tell("kill");
  CHECK(scene.log.health == std::vector<float>{0});
  scene.vexx.health = 0;
  scene.Step();
  tell("ask");
  CHECK(scene.log.sounds[1] == 1);
}

static void TestVexxIsSafe() {
  Scene scene;
  scene.Add({LinkOf(Cause("Entered"), {Event("Hide", {Value("es", 1)}), Event("Remove", {Value("es", 2)}), Event("Play sound", {Value("es", 2)})})},
            "BoxRegion");
  scene.AddVexx();
  scene.Step();
  CHECK(scene.Get(2).IsActive() && scene.log.sounds[2] == 1);
}

// A heart opens the menu that saves the game, but not if it has been removed before.
static void TestSaveWish() {
  for (const bool isRemoved : {false, true}) {
    Scene scene;
    vexxed::TextPart save = Event("Level", {Value("ed", 0.5), Value("do", 16), Words("ln", "$/Data/Levels/frontend\\MemoryCard\\InGameSave\\InGameSave.atr")});
    std::vector<vexxed::TextPart> events{save};
    if (isRemoved)
      events.push_back(Event("Remove", {Value("ed", 0.2)}));
    scene.Add({LinkOf(Cause("Setup"), std::move(events))});
    scene.Step();
    CHECK(!scene.links->TakeSaveWish());
    for (int i = 0; i < 60; ++i)
      scene.Step();
    CHECK(scene.links->TakeSaveWish() == !isRemoved);
    CHECK(!scene.links->TakeSaveWish());
  }
}

// Regions also notice the objects that their links name, but no others.
static void TestVisits() {
  Scene scene;
  scene.Add({LinkOf(Cause("Entered", {Words("n", "Ball")}), {Sound()}), LinkOf(Cause("Exited", {Value("types", 64)}), {Event("Screen flash")})}, "BoxRegion");
  LinkedLevel::Type creature;
  creature.kinds = 64;
  scene.Add({}, "Actor", creature).name = "ball";
  scene.Add({}).name = "Stone";
  for (const std::size_t i : {2, 3})
    scene.level.objects[i].position = {5, 0, 0};
  scene.AddVexx();
  scene.vexx.middle = {9, 0, 0};
  const auto move = [&](std::size_t object, float x) {
    scene.links->MoveCreature(object, {x, 0, 0}, {}, 1, false, scene.log);
    scene.Step();
  };
  scene.Step();
  move(3, 0);
  CHECK(scene.log.sounds[1] == 0);
  move(2, 0);
  scene.Step();
  CHECK(scene.log.sounds[1] == 1 && scene.log.flashes == 0);
  move(3, 5);
  CHECK(scene.log.flashes == 0);
  move(2, 5);
  CHECK(scene.log.sounds[1] == 1 && scene.log.flashes == 1);
  // One that has not the setting 32 goes through without being noticed, like the invisible helpers of the keystone in the Podling Garden
  Scene other;
  other.Add({LinkOf(Cause("Entered", {Words("n", "Helper")}), {Sound()})}, "BoxRegion");
  other.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 0), Value("v", 0)})})}).position = {50, 0, 0};
  other.level.objects.back().name = "Helper";
  other.level.objects.back().entersRegions = false;
  other.Step();
  other.Step();
  CHECK(other.log.sounds[1] == 0 && Near(other.Get(2).position[0], 0));
}

static void TestDoors() {
  const auto door = [](int action, const std::string& level) {
    return Event("Level", {Value("do", action), Words("ln", level), Words("en", "Cellar")});
  };
  Scene scene;
  scene.Add({LinkOf(Cause("Entered"), {Event("Hist", {Words("hstf", "$\\Data\\A.hst"), Value("itm", 3), Value("val", 7)}),
                                       door(1, "$/Data/Levels/House\\House.atr"), Event("Screen flash")})}, "BoxRegion");
  scene.AddVexx();
  scene.vexx.middle = {9, 0, 0};
  scene.Step();
  CHECK(scene.log.doors.empty());
  scene.vexx.middle = {0, 0, 0};
  scene.Step(1 / 60.0f, 3); // he stays inside, but goes only once
  CHECK(scene.log.doors == std::vector<std::string>({"data\\levels\\house\\house.atr>Cellar"}) && scene.log.flashes == 1);

  // The next level knows what happened in this one
  Scene next;
  next.Add({LinkOf(Cause("Setup"), {Event("Hist", {Words("hstf", "$\\Data\\A.hst"), Value("itm", 3), Value("val", 1), Value("fnc", 1)}),
                                   door(0x80, "a.atr"), door(0x10, "Data\\Levels\\frontend\\menu.atr"), door(0x40, "early.atr"), door(1, "")})});
  next.links = std::make_unique<LevelLinks>(next.level, 1, scene.links->Saved());
  next.Step();
  CHECK(next.links->Saved().at({"data\\a.hst", 3}) == 8);
  CHECK(next.log.doors == std::vector<std::string>({"a.atr>Cellar"})); // menus and levels in the background are no doors

  // On top of the others: an interior is a door, but not the level itself, what lies over the game, or what a portal only prepares.
  Scene tower;
  const auto prepared = [](int options) {
    return Event("Level", {Value("do", 16), Value("f", options), Words("ln", "portal.atr")});
  };
  tower.Add({LinkOf(Cause("Setup"), {door(0x10, "$/Data/Levels/huds\\gameover\\gameover.atr"), prepared(1472), prepared(288), prepared(256),
                                     door(0x2000, "tower.atr"), door(0x10, "tower.atr")})});
  tower.Step();
  CHECK(tower.log.doors == std::vector<std::string>({"tower.atr>Cellar"}));
}

// Formulas, and the points of a combo
static void TestFormulas() {
  const auto calculate = [](const std::string& text, float x) { // m5 afterwards
    Scene scene;
    scene.Add({LinkOf(Cause("Setup"), {Event("Calc.", {Words("f", "m5 = -1"), Value("x", 0)}), Event("Hist", {Words("hstf", "in.hst"), Value("itm", 1), Value("val", x)}),
                                       Event("Calc.", {Words("f", text), Value("x", 1), Words("hf", "in.hst"), Value("hi", 1)}),
                                       Event("Hist", {Words("hstf", "out.hst"), Value("itm", 1), Value("fnc", 12)})})});
    scene.Step();
    return scene.links->Saved("out.hst", 1);
  };
  CHECK(calculate("m5 = max( min( X , 35 ) , -70 )", 90) == 35 && calculate("m5 = max( min( X , 35 ) , -70 )", -90) == -70);
  CHECK(calculate("m5 = MAX(1, x, 3) % 4", 6) == 2 && calculate("m5=+2-1*3", 0) == -1 && calculate("m5 = (x - 1) * (x - 1)", 5) == 16);
  CHECK(calculate("m1 = m10 = 4, m5 = m1 + m10", 0) == 8 && calculate("m5 = x > 3 and x <= 5", 5) == 1 && calculate("m5 = x == 1 or x != 5", 5) == 0);
  for (const char* wrong : {"m5 = 1 and 1 or 1", "m5 = min(1", "m5 = 2 +", "m5 = minx", "9", "m5 = 1 2", "m5 = 1 / 0", "m0 = 1", ""})
    CHECK(calculate(wrong, 1) == -1 || std::string(wrong) == "9");
  CHECK(calculate("m5 = " + std::string(1000, '('), 1) == -1);
}

static void TestCombo() {
  Scene scene;
  scene.Add({LinkOf(Cause("Name", {Words("name", "Hit")}),
                    {Event("lc_vsc", {Value("v", 2), Value("c", 7), Value("v1", 1)}), Event("jscase", {Value("sc", 2), Value("a", 2)}),
                     Event("jscase", {Value("sc", 12), Value("a", 3)}), Event("Calc.", {Words("f", "m2 = m2 * m2 * m3")}),
                     Event("Calc.", {Words("f", "m2 = m2 + X"), Value("x", 1), Words("hf", "game.hst"), Value("hi", 115)}),
                     Event("Hist", {Words("hstf", "game.hst"), Value("itm", 115), Value("fnc", 9)})})});
  scene.Step();
  LinkTrigger hit;
  hit.kind = CauseKind::Name;
  hit.name = "Hit";
  const auto strike = [&](int count, int creatures) {
    scene.log.stuns = {count, creatures};
    scene.links->Tell(1, hit, scene.log);
    return scene.links->Saved("game.hst", 115);
  };
  CHECK(strike(0, 1) == 0);
  CHECK(strike(1, 1) == 1);
  CHECK(strike(3, 2) == 19);
}

// The links of Vexx's own type take the hour from level to level, in the saved value 67.
static void TestCarriedHour() {
  Scene scene;
  const auto text = [] { return Words("hstf", "$\\Data\\Game.hst"); };
  scene.Add({LinkOf(Cause("Level.", {Value("an", 512)}), {Event("Calc.", {Words("f", "m1=x/1000"), Value("x", 1), Words("hf", "$\\Data\\Game.hst"), Value("hi", 67)}),
                                                       Event("ChCh", {Value("tach", 28), Value("v", 1), Value("m", 1), Value("time", 2), Value("c", 1)})}),
             LinkOf(Cause("Name", {Words("name", "Store")}), {Event("Calc.", {Words("f", "m2=1000*x"), Value("x", 3), Value("ch", 36)}),
                                                             Event("Hist", {text(), Value("itm", 67), Value("fnc", 9)})})});
  scene.vexx.object = 1;
  scene.links = std::make_unique<LevelLinks>(scene.level);
  scene.links->SetSaved("data\\game.hst", 67, 250);
  const auto step = [&](int times) {
    for (int i = 0; i < times; ++i) {
      scene.Step();
      scene.day = scene.links->TakeDay().value_or(scene.day);
    }
  };
  step(62);
  CHECK(std::fabs(scene.day - 0.375f) < 0.01f); // half of the way from noon after one second
  step(62);
  CHECK(std::fabs(scene.day - 0.25f) < 0.001f);
  scene.day = 0.75f; // a sundial
  step(1);
  LinkTrigger store;
  store.kind = CauseKind::Name;
  store.name = "Store";
  scene.links->Tell(1, store, scene.log);
  CHECK(scene.day == 0.75f && scene.links->Saved("data\\game.hst", 67) == 750);
}

// Links hear when Vexx goes to another level, and when he comes out of a rift.
static void TestLeaving() {
  Scene scene;
  const auto hear = [](int bits, int item) {
    return LinkOf(Cause("Level.", {Value("an", bits)}), {Event("Hist", {Words("hstf", "$\\Data\\Game.hst"), Value("itm", item), Value("val", 1)})});
  };
  scene.Add({hear(2048, 1), hear(32, 2), hear(4, 3)});
  scene.links = std::make_unique<LevelLinks>(scene.level);
  scene.links->ComeOutOfRift();
  for (int i = 0; i < 3; ++i)
    scene.Step();
  const auto saved = [&](int item) { return scene.links->Saved("data\\game.hst", item); };
  CHECK(saved(1) == 0 && saved(2) == 0 && saved(3) == 1);
  scene.links->Leave(LevelLinks::kLeaves, scene.log);
  CHECK(saved(1) == 1 && saved(2) == 0);
  scene.links->Leave(LevelLinks::kLeavesThroughRift, scene.log);
  CHECK(saved(2) == 1);
}

// A medallion at the back of a monster, and a wheel that turns by itself
static void TestJoints() {
  Scene scene;
  LinkedLevel::Type monster, medallion;
  monster.hotPoints.push_back({"Back", "", -1, {0, 2, 0}});
  medallion.hotPoints.push_back({"connect", "", -1, {0, 0, 1}});
  scene.Add({LinkOf(Cause("Setup"), {Event("MachConn", {Value("targetid", 2), Words("shp", "back"), Words("thp", "connect")})}),
             LinkOf(Heard("turn"), {Event("ChCh", {Value("targetid", 1), Value("tach", 7), Value("v", 90)})})}, "Actor", monster).position = {10, 0, 0};
  scene.Add({}, "Actor", medallion).position = {50, 0, 0};
  scene.Add({}).spin = {0, 30, 0};
  for (auto& object : scene.level.objects)
    object.place = PlaceObject(object.position, object.degrees, object.scale);
  scene.Step(1 / 60.0f, 2);
  const auto isAt = [&](const Vector& place) { return vector_math::Length(vector_math::operator-(scene.Get(2).position, place)) < 0.01f; };
  CHECK(isAt({10, 2, -1}));
  LinkTrigger turn;
  turn.kind = CauseKind::Name;
  turn.name = "turn";
  scene.links->Tell(1, turn, scene.log);
  scene.Step(1 / 60.0f, 2);
  CHECK(isAt({9, 2, 0}) || isAt({11, 2, 0}));
  scene.Step(1 / 60.0f, 56);
  CHECK(std::fabs(scene.Get(3).degrees[1] - 30) < 0.6f); // after a second
}

// A troll holds a jar in a bubble: the bubble goes into his hand, and the jar that was fixed to it in the same moment goes along.
static void TestJointsInChain() {
  Scene scene;
  LinkedLevel::Type troll;
  troll.hotPoints.push_back({"Hand", "", -1, {0, 2, 0}});
  scene.Add({LinkOf(Cause("Setup"), {Event("MachConn", {Value("targetid", 2), Words("shp", "hand")})})}, "Actor", troll).position = {10, 0, 0};
  scene.Add({LinkOf(Cause("Setup"), {Event("MachConn", {Value("targetid", 3)})})}).position = {50, 0, 0};
  scene.Add({}).position = {50, 1, 0};
  for (auto& object : scene.level.objects)
    object.place = PlaceObject(object.position, object.degrees, object.scale);
  scene.Step(1 / 60.0f, 2);
  const auto isAt = [&](std::size_t object, const Vector& place) { return vector_math::Length(vector_math::operator-(scene.Get(object).position, place)) < 0.01f; };
  CHECK(isAt(2, {10, 2, 0}) && isAt(3, {10, 3, 0}));
}

// An event for the Deity reaches the object that is the Deity of the level, wherever it stands among the others.
static void TestDeity() {
  Scene scene;
  constexpr int kDeity = 4;
  scene.Add({LinkOf(Cause("Setup"), {Event("Name.", {Value("targetid", 77), Value("es", kDeity), Words("name", "count")})})});
  scene.Add({LinkOf(Heard("count"), {Event("Play sound")})});
  scene.Add({LinkOf(Heard("count"), {Event("Play sound")})}, "Deity");
  scene.Step(1 / 60.0f, 2);
  CHECK(scene.log.sounds[2] == 0 && scene.log.sounds[3] == 1);
}

// A lift that is off at the start stands still until a link sends it on its way, and it goes although it is still off.
// What is held does not spin.
static void TestLiftThatIsOff() {
  using vexxed::LevelPath;
  Scene scene;
  std::vector<LevelPath::Point> points(2);
  points[1].position = {0, 9, 0};
  points[1].duration = 1;
  scene.level.paths.push_back(LevelPath("", 9, LevelPath::Type::Once, true, false, points));
  constexpr int kGo = 0x10;
  LinkedLevel::Object& lift = scene.Add({});
  lift.pathId = 9;
  lift.isOn = false;
  scene.Add({LinkOf(Cause("Setup"), {Event("Hold", {Value("targetid", 2), Value("p1f", -1)})})}).spin = {0, 30, 0};
  scene.Add({LinkOf(Heard("go"), {Event("Path", {Value("targetid", 1), Value("do", kGo)})}), LinkOf(Heard("stop"), {Event("Turn off", {Value("targetid", 1)})})});
  const auto tell = [&](const char* name) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::Name;
    trigger.name = name;
    scene.links->Tell(3, trigger, scene.log);
  };
  scene.Step(1 / 60.0f, 30);
  CHECK(scene.Get(1).position[1] == 0 && std::fabs(scene.Get(2).degrees[1]) < 0.01f);
  tell("go");
  scene.Step(1 / 60.0f, 30);
  const float half = scene.Get(1).position[1];
  CHECK(!scene.Get(1).isOn && half > 3 && half < 6);
  tell("stop");
  scene.Step(1 / 60.0f, 30);
  CHECK(std::fabs(scene.Get(1).position[1] - half) < 0.5f);
}

// Covers FindSource (FingerOfObject), FindTarget (DrivingObject/DrivenByObject), ChangeMode (UseP/empty New/SpTa), Hey (K), and Vel. (P=0/2).
static void TestExtraLinkEvents() {
  Scene scene;
  scene.AddVexx(); // 1
  LinkedLevel::Type parentType;
  parentType.modes = {{"Open", "", 1, true, 0}, {"Close", "", 1, true, 0}};
  LinkedLevel::Type childType;
  childType.modes = {{"Open", "", 1, true, 0}, {"Idle", "", 1, true, 0}};
  childType.gravity = 1;
  // 2: parent, fingers 4
  scene.Add({LinkOf(Cause("Setup"), {Event("Finger", {Value("targetid", 4), Value("k", 0)}),
                                     Event("Change mode", {Words("new", "Open")})})},
            "Actor", parentType);
  // 3: child attached to 2, tests UseP, empty New replay, DrivingObject (11) and DrivenByObject (12) targets, Hey K=1, and Vel. P=0
  scene.Add({LinkOf(Cause("Setup"), {Event("MachConn", {Value("a", 0), Value("ee", 0), Value("targetid", 3), Value("es", 0)}),
                                     Event("Change mode", {Value("spta", 2), Words("new", "jump")})}),
             LinkOf(Heard("sync"), {Event("Change mode", {Value("usep", 1), Words("defm", "Idle")}),
                                    Event("Change mode", {Words("new", "")}),
                                    Event("Play sound", {Value("es", 11), Value("targetid", 3)}),
                                    Event("Play sound", {Value("es", 12), Value("targetid", 2)}),
                                    Event("Hey", {Value("targetid", 3), Value("ee", 6), Value("k", 1), Words("m", "ping")})}),
             LinkOf(Heard("launch"), {Event("Vel.", {Value("ac", 0), Value("p", 0), Value("ok", 0), Value("x", 10), Value("y", 0), Value("z", 0), Value("s", 5)})})},
            "Actor", childType);
  // 4: fingered by 2, and fingers 1 (Vexx) so Hey(target=2, ee=6, k=1) resolves source=2->finger=4 and subject=4->finger=1.
  scene.Add({LinkOf(Cause("Setup"), {Event("Finger", {Value("targetid", 1), Value("k", 0)})})});
  // Attach 3 to 2 (source=2, target=3) via object 2's link
  scene.level.objects[2].links = ReadLinks(Group("actor", {
      LinkOf(Cause("Setup"), {Event("Finger", {Value("targetid", 4), Value("k", 0)}),
                              Event("MachConn", {Value("a", 0), Value("targetid", 3)}),
                              Event("Change mode", {Words("new", "Open")})}),
  }));
  scene.level.objects[3].links = ReadLinks(Group("actor", {
      LinkOf(Cause("Setup"), {Event("Change mode", {Value("spta", 2), Words("new", "jump")})}),
      LinkOf(Heard("sync"), {Event("Change mode", {Value("usep", 1), Words("defm", "Idle")}),
                             Event("Change mode", {Words("new", "")}),
                             Event("Play sound", {Value("es", 11), Value("targetid", 3)}),
                             Event("Play sound", {Value("es", 12), Value("targetid", 2)}),
                             Event("Hey", {Value("targetid", 2), Value("ee", 6), Value("k", 1), Words("m", "ping")})}),
      LinkOf(Heard("launch"), {Event("Vel.", {Value("ac", 0), Value("p", 0), Value("ok", 0), Value("x", 10), Value("y", 0), Value("z", 0), Value("s", 5)})}),
  }));
  scene.Step();
  CHECK((scene.log.vexxModes == std::vector<std::string>{"jump"}));
  LinkTrigger sync;
  sync.kind = CauseKind::Name;
  sync.name = "sync";
  scene.links->TellAll(sync, scene.log);
  // Child synced to parent's "Open" mode, replayed "Open", sent DrivingObject sound to 2, DrivenByObject sound to 3, and Hey(K=1) with subject=1 (target 2's finger 4's finger 1).
  CHECK(scene.Get(3).mode == "Open" && scene.log.modes.size() == 3);
  CHECK(scene.log.sounds[2] == 1 && scene.log.sounds[3] == 1);
  CHECK(scene.log.said.size() == 1 && scene.log.said[0].first == "ping" && scene.log.said[0].second == 1);
  // Straight-line Vel. (P=0) sets speed along X = 5.
  LinkTrigger launch;
  launch.kind = CauseKind::Name;
  launch.name = "launch";
  scene.links->TellAll(launch, scene.log);
  CHECK(Near(scene.Get(3).speed[0], 5) && Near(scene.Get(3).speed[1], 0));
}

static void TestLevelStack() {
  LevelStack stack;
  stack.PushSoon({"data\\levels\\hub.atr", "start", false, false, false});
  stack.PushSoon({"data\\levels\\world1.atr", "portal", false, true, false});
  const auto activated = stack.ApplyPending();
  CHECK(activated.size() == 1 && stack.Active().size() == 1 && stack.Standby().size() == 1);
  CHECK(stack.FindByFile("DATA/LEVELS/HUB.ATR") == stack.Top());
  CHECK(stack.FindByFile("data\\levels\\world1.atr") != nullptr && stack.FindByFile("data\\levels\\world1.atr")->isStandby);

  stack.AddStandbyChild("data\\levels\\hub.atr", "data\\levels\\world1.atr");
  CHECK(stack.PrepareForPlayerEntry("data\\levels\\hub.atr") && stack.Top()->isPreparedForPlayer);
  CHECK(stack.PrepareForLevelLoad("data\\levels\\hub.atr", "data\\levels\\world2.atr"));

  // Push overlay that allows lower levels to update, with distinct time scales.
  LevelStack::Entry hud;
  hud.file = "data\\levels\\hud.atr";
  hud.timeScale = 0.5f;
  hud.allowsOthersToUpdate = true;
  stack.Push(hud);
  stack.SetTimeScale("data\\levels\\hub.atr", 2.0f);
  const auto steps = stack.LevelsToUpdate(1.0f);
  CHECK(steps.size() == 2 && steps[0].index == 1 && Near(steps[0].scaledSeconds, 0.5f));
  CHECK(steps[1].index == 0 && Near(steps[1].scaledSeconds, 2.0f));

  // Move to standby and restore via PushSoon.
  CHECK(stack.MoveToStandby("data\\levels\\hub.atr") && stack.Active().size() == 1 && stack.Standby().size() == 2);
  stack.PushSoon({"data\\levels\\hub.atr", "rift", false, false, false});
  stack.ApplyPending();
  CHECK(stack.Active().size() == 2 && stack.Top()->entrance == "rift" && !stack.Top()->isStandby);

  // Reset, Reload, RestartLevel, RemoveEmpty, RemoveDead.
  const auto genBefore = stack.Top()->generation;
  CHECK(stack.Reset("data\\levels\\hub.atr") && stack.Top()->generation == genBefore + 1);
  CHECK(stack.Reload("data\\levels\\hub.atr") && stack.Top()->generation == genBefore + 2 && !stack.Top()->isPendingReload);
  CHECK(stack.RestartLevel("data\\levels\\hub.atr", "respawn") && stack.Top()->entrance == "respawn");
  LevelStack::Entry empty;
  stack.Push(empty);
  stack.RemoveEmpty();
  CHECK(stack.Active().size() == 2);
  stack.Top()->isDead = true;
  stack.RemoveDead();
  CHECK(stack.Active().size() == 1);
  CHECK(stack.PrepareStandby("data\\levels\\hud.atr"));
  CHECK(stack.MovePendingToStandby() == 1 && stack.Standby().size() == 2 && stack.Active().empty());
}

static void TestActorHelpersAndRegions() {
  Scene scene;
  scene.AddVexx(); // 1
  // 2: Box region (water, density = 1) centered at (0, 0, 0) scale (4, 4, 4)
  auto& water = scene.Add({}, "BoxRegion");
  water.scale = {4, 4, 4};
  water.place = PlaceObject(water.position, water.degrees, water.scale);
  water.region.density = 1.0f;
  // 3: Destructible actor with maxHealth=5, minDamage=2, au_d=15
  LinkedLevel::Type crateType;
  crateType.health = 5;
  crateType.maxHealth = 5;
  crateType.minDamage = 2;
  crateType.updateDistance = 15;
  crateType.density = 0.5f;
  crateType.fallRadius = 0.5f;
  crateType.mass = 1.0f;
  auto& crate = scene.Add({LinkOf(Cause("Damaged"), {Sound(3)}), LinkOf(Cause("Died"), {Sound(3)})}, "Actor", crateType);
  crate.position = {0, 0, 0};
  crate.place = PlaceObject(crate.position, crate.degrees, crate.scale);
  // 4: Creature actor at (1, 0, 0)
  LinkedLevel::Type foeType;
  foeType.creature = TextPart{};
  foeType.hitRadius = 0.5f;
  foeType.kinds = 32;
  auto& foe = scene.Add({}, "Foe", foeType);
  foe.position = {1, 0, 0};
  foe.place = PlaceObject(foe.position, foe.degrees, foe.scale);
  // 5: Carrier platform at (10, 0, 0) and 6: Passenger at (11, 0, 0)
  auto& carrier = scene.Add({});
  carrier.position = {10, 0, 0};
  carrier.place = PlaceObject(carrier.position, carrier.degrees, carrier.scale);
  auto& rider = scene.Add({});
  rider.position = {11, 0, 0};
  rider.place = PlaceObject(rider.position, rider.degrees, rider.scale);
  // 7: Actor with weighted Mode clips
  LinkedLevel::Type weightedType;
  LinkedLevel::Mode dance{"Dance", "a.anm", 1, true, false, 0};
  dance.clips = {{"a.anm", "", 1, 0.0f, true, false}, {"b.anm", "", 1, 10.0f, true, false}};
  weightedType.modes = {{"Idle", "idle.anm", 1, true, false, 0}, dance};
  scene.Add({LinkOf(Heard("dance"), {Event("Change mode", {Words("new", "Dance")})})}, "Actor", weightedType);
  // 8: Harm region hurting creatures (kind 32) and destructible actors
  auto& harmReg = scene.Add({}, "SphereRegion");
  harmReg.position = {1, 0, 0};
  harmReg.scale = {4, 4, 4};
  harmReg.place = PlaceObject(harmReg.position, harmReg.degrees, harmReg.scale);
  harmReg.harm.touch = 3;
  harmReg.harm.targets = 32;

  scene.vexx.middle = {0, 0, 0};
  scene.Step();

  // Signed distance & water depth
  CHECK(scene.links->RegionSignedDistance(0, {0, 0, 0}) < 0);
  CHECK(scene.links->RegionSignedDistance(0, {5, 0, 0}) > 0);
  CHECK(scene.links->EstimateDepth(3) > 1.5f);

  // UpdateReferencePoint & IsWithinUpdateDistance
  CHECK(scene.links->IsWithinUpdateDistance(3));
  scene.vexx.middle = {50, 0, 0};
  scene.Step();
  CHECK(!scene.links->IsWithinUpdateDistance(3));

  // DamageObject enforces minDamage and clamps to 0 + fires Damaged/Died
  CHECK(!scene.links->DamageObject(3, 1.0f, scene.log)); // below minDamage=2
  CHECK(scene.links->DamageObject(3, 2.0f, scene.log) && Near(scene.Get(3).health, 3.0f));
  CHECK(scene.log.sounds[3] == 1);
  // DamageInRadius hurts creature 4 and finishes crate 3
  const auto beforeHurt = scene.log.hurtCreatures.size();
  scene.links->DamageInRadius({0.5f, 0, 0}, 2.0f, 3.0f, scene.log);
  CHECK(scene.log.hurtCreatures.size() > beforeHurt && Near(scene.Get(3).health, 0.0f));
  CHECK(scene.log.sounds[3] == 3); // Damaged + Died

  // Passengers carried when carrier turns
  scene.links->AddPassenger(5, 6);
  CHECK(scene.links->TurnObject(5, {0, 90, 0}, scene.log));
  CHECK(std::fabs(scene.Get(6).position[0] - 10.0f) < 0.05f && std::fabs(std::fabs(scene.Get(6).position[2]) - 1.0f) < 0.05f);

  // StepObject steps onto a low ledge when blocked horizontally
  scene.log.onBump = [](std::size_t, const Vector& from, const Vector& way, float) -> std::optional<LevelLinks::Output::Bump> {
    if (from[1] < 0.5f && way[0] > 0)
      return LevelLinks::Output::Bump{0.5f, {-1, 0, 0}, 0};
    return std::nullopt;
  };
  scene.links->SetSolid(6, true, scene.log);
  const float beforeX = scene.Get(6).position[0];
  CHECK(scene.links->StepObject(6, {1, 0, 0}, 1.0f, scene.log));
  CHECK(scene.Get(6).position[0] > beforeX + 0.9f && scene.Get(6).position[1] > 0.5f);
  scene.log.onBump = nullptr;

  // NudgeObjects separates overlapping objects & ScaleObject updates scale
  CHECK(scene.links->ScaleObject(5, {2, 2, 2}, scene.log) && Near(scene.Get(5).scale[0], 2.0f));
  scene.links->NudgeObjects(5, 6, scene.log);

  // Weighted PickMode picks "b.anm" (freq 10 vs 0)
  LinkTrigger danceTrig;
  danceTrig.kind = CauseKind::Name;
  danceTrig.name = "dance";
  scene.links->Tell(7, danceTrig, scene.log);
  CHECK(!scene.log.modeAnimations.empty() && scene.log.modeAnimations.back() == "b.anm");

  // TakeLinksFrom copies links from 7 to 5
  scene.links->TakeLinksFrom(5, 7);
}

int main() {
  TestLevelStack();
  TestActorHelpersAndRegions();
  TestExtraLinkEvents();
  TestEndsOfSounds();
  TestSetSolid();
  TestSmallEvents();
  TestMissingForVexx();
  TestSizeAndLeanOfVexx();
  TestTurnAlong();
  TestDaySetByLink();
  TestAnswerDuringEvent();
  TestCreatureCodeDuringEvent();
  TestJoints();
  TestJointsInChain();
  TestDeity();
  TestLiftThatIsOff();
  TestSaveWish();
  TestFormulas();
  TestCombo();
  TestCarriedHour();
  TestLeaving();
  TestVisits();
  TestDoors();
  TestSetupAndNames();
  TestRegions();
  TestHiddenRegion();
  TestPushingRegions();
  TestRegionThatIsOff();
  TestCameraInRegion();
  TestLake();
  TestAskingVexx();
  TestRingOnWire();
  TestAskingAnother();
  TestAskingWhereItIs();
  TestCameraLeavesWater();
  TestShowingVexx();
  TestHiddenVexx();
  TestTouches();
  TestCountersAndTimers();
  TestStandingStill();
  TestHistoryAndConditions();
  TestEventsOfHisModes();
  TestGroundCondition();
  TestComingBack();
  TestChannels();
  TestHeldObjectsStay();
  TestHeldSpares();
  TestOwnSpeedOfVexx();
  TestWhatCarriesVexx();
  TestModes();
  TestReset();
  TestResetGoesOn();
  TestVexxIsSafe();
  TestVexxHealth();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
