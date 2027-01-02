// Tests of what Vexx takes and of objects that appear while the game runs, with a level made here.
#include "game/blow_targets.hpp"
#include "game/level_links.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static const char kShard[] = "data\\actors\\shard.atr";
static const char kGame[] = "$\\Data\\History\\Game.hst";

struct Log : LevelLinks::Output {
  std::vector<std::size_t> sounds;
  float healed = 0;
  std::vector<std::string> modes; // of Vexx
  float floor = -1000;            // the height of the ground
  std::size_t floorObject = LevelLinks::kNone;
  void PlaySound(std::size_t object, const LinkEvent&) override { sounds.push_back(object); }
  int hurts = 0;
  HarmKind lastKind = HarmKind::Usual;
  std::vector<std::size_t> hurtCreatures;
  bool HurtVexx(std::size_t, float, HarmKind kind) override { ++hurts; lastKind = kind; return true; }
  std::map<std::size_t, Vector> pushes;
  void PushCreature(std::size_t object, const Vector& speed) override { pushes[object] = speed; }
  void HurtCreature(std::size_t object, float) override { hurtCreatures.push_back(object); }
  void Heal(float health) override { healed += health; }
  void ChangeVexx(const std::string& mode) override { modes.push_back(mode); }
  VexxOrder order;
  void OrderVexx(const VexxOrder& now) override { order = now; }
  std::optional<Bump> FindBump(std::size_t, const Vector& from, const Vector& way, float radius) override {
    if (from[1] + way[1] - radius > floor)
      return std::nullopt;
    return Bump{0, {0, 1, 0}, 1, floorObject};
  }
};

struct Scene {
  LinkedLevel level;
  Log log;
  std::unique_ptr<LevelLinks> links;
  LevelLinks::Visitor vexx;

  Scene() { // the level itself is 0, and Vexx 1
    level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>();
    Add({}, {0, 0, 0}, 0).name = "Vexx";
    vexx.object = 1;
    vexx.canTake = true;
  }
  LinkedLevel::Object& Add(Parts links, Vector position, std::uint32_t kinds = LinkedLevel::kPickup, const std::string& file = "") {
    LinkedLevel::Type type;
    type.file = file;
    type.kinds = kinds;
    if (kinds == LinkedLevel::kPickup)
      type.balls.push_back({{}, 0.5f});
    LinkedLevel::Object& object = level.objects.emplace_back();
    object.type = std::make_shared<LinkedLevel::Type>(std::move(type));
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.position = position;
    object.place = PlaceObject(position, {}, {1, 1, 1});
    object.links = ReadLinks(Group("actor", std::move(links)));
    return object;
  }
  void Start(LevelLinks::SavedValues saved = {}) { links = std::make_unique<LevelLinks>(level, 1, std::move(saved)); }
  void Step(float seconds = 1 / 60.0f, int times = 1) {
    for (int i = 0; i < times; ++i)
      links->Update(seconds, &vexx, 0.5f, log);
  }
};

static TextPart Sound() { return Event("Play sound", {Value("targetid", 0)}); }
static TextPart CountOne(int item) { return Event("Hist", {Words("hstf", kGame), Value("itm", item), Value("val", 1), Value("fnc", 1)}); }

static void TestTargets() {
  Scene scene;
  LinkedLevel::Type type;
  type.health = 2;
  type.targets = {{{0, 1, 0}, 1}};
  LinkedLevel::Object& target = scene.Add({}, {10, 0, 0});
  target.type = std::make_shared<LinkedLevel::Type>(type);
  scene.Add({}, {10, 0, 0}).type = std::make_shared<LinkedLevel::Type>(); // cannot be struck
  scene.Start();
  BlowTargets targets(scene.level);
  const auto strike = [&](Vector from, Vector to, int number, float damage = 1) { return targets.Strike(*scene.links, from, to, 0.5f, number, damage); };
  CHECK(strike({0, 1, 0}, {8.4f, 1, 0}, 1).empty() && strike({10, 3, -5}, {10, 3, 5}, 1).empty()); // too short, and above it
  CHECK(strike({0, 1, 0}, {20, 1, 0}, 1, 0).empty());                                              // hurts nobody
  const auto first = strike({0, 1, 0}, {20, 1, 0}, 1); // goes through it; both ends are far away
  CHECK(first.size() == 1 && first[0].object == 2 && first[0].health == 1);
  CHECK(strike({10, 1, 0}, {10, 1, 0}, 1).empty()); // the same attack
  const auto second = strike({10, 1, 0}, {10, 1, 0}, 2, 5);
  CHECK(second.size() == 1 && second[0].health == 0 && strike({10, 1, 0}, {10, 1, 0}, 3).empty());
}

// Vexx takes the nearest thing in front of him that may be carried, holds it over his head, and throws it away.
static void TestCarried() {
  Scene scene;
  LinkedLevel::Type type;
  type.fallRadius = 0.5f;
  type.gravity = 1;
  type.friction = 10;
  type.elasticity = 0.125f;
  type.flags = 1;
  const auto head = std::make_shared<LinkedLevel::Type>(type);
  scene.Add({LinkOf(Cause("Taken"), {Sound()}), LinkOf(Cause("Dropped", {Value("t", 8)}), {Event("Set", {Value("off", 0x100000)})})}, {0, 0.5f, -2}).type = head;
  scene.Add({}, {1.5f, 0.5f, -2}).type = head; // more to the side
  scene.log.floor = 0;
  scene.Start();
  const Vector vexx = {0, 0.7f, 0}; // he looks towards smaller z
  CHECK(!scene.links->Lift(vexx, 3.14f, scene.log) && !scene.links->Lift({0, 0.7f, 5}, 0, scene.log));
  CHECK(scene.links->Lift(vexx, 0, scene.log) && scene.links->HasBurden() && scene.log.sounds.size() == 1);
  const auto& now = scene.links->Get(2);
  CHECK(!now.IsSolid());
  scene.links->MoveBurden(vexx, 0, 0.2f, std::nullopt, 1 / 60.0f, scene.log);
  CHECK(now.position == Vector({0, 0.5f, -2})); // his hands are not there yet
  for (int i = 0; i < 60; ++i)
    scene.links->MoveBurden(vexx, 0, static_cast<float>(i) / 60, std::nullopt, 1 / 60.0f, scene.log);
  CHECK(now.position[1] > 1.3f && now.position[2] > -0.6f);
  vexxed::Matrix hands = vexxed::kNoChange;
  hands[1][3] = 3;
  scene.links->MoveBurden(vexx, 0, 0, hands, 1 / 60.0f, scene.log);
  CHECK(now.position == Vector({0, 3, 0}));
  scene.links->DropBurden(vexx, 0, true, scene.log);
  CHECK(!scene.links->HasBurden() && now.IsSolid() && now.speed[2] < -5.9f && now.speed[1] > 2.9f);
  scene.Step(1 / 60.0f, 300);
  CHECK(now.position[2] < -3 && now.position[1] < 0.6f && std::fabs(now.speed[2]) < 0.01f);
  CHECK(!now.mayBeCarried && !scene.links->Lift({0, 0.7f, now.position[2] + 1}, 0, scene.log)); // its link has forbidden it
}

// A loose thing rides on what it has come down on, if that is made to carry (kind 256). On anything else it stays behind.
static void TestLooseThingsRide() {
  for (const bool carries : {true, false}) {
    Scene scene;
    LinkedLevel::Object& platform = scene.Add({LinkOf(Cause("Name", {Words("name", "Go")}), {Event("ChCh", {Value("tach", 0), Value("app", 1), Value("v", 10), Value("time", 1)})})}, {0, 0, 0});
    platform.kinds = carries ? 256 : 1;
    const std::size_t ground = scene.level.objects.size() - 1;
    auto& thing = scene.Add({}, {0, 0.6f, 0}, 1);
    auto type = std::make_shared<LinkedLevel::Type>(*thing.type);
    type->fallRadius = 0.5f;
    type->gravity = 1;
    type->friction = 10;
    type->elasticity = 0.125f;
    thing.type = type; // no ball to kick: it falls from the start all the same, as everything with a weight and a gravity does
    const std::size_t crate = scene.level.objects.size() - 1;
    scene.log.floor = 0;
    scene.log.floorObject = ground;
    scene.vexx.middle = {50, 1, 50}; // out of the way
    scene.Start();
    scene.Step(1 / 60.0f, 30); // it comes to rest
    vexxed::LinkTrigger go;
    go.kind = vexxed::CauseKind::Name;
    go.name = "go";
    scene.links->Tell(ground, go, scene.log);
    scene.Step(1 / 60.0f, 70);
    CHECK(std::fabs(scene.links->Get(ground).position[0] - 10) < 0.01f);
    CHECK(carries ? std::fabs(scene.links->Get(crate).position[0] - 10) < 0.2f : std::fabs(scene.links->Get(crate).position[0]) < 0.2f);
  }
}

// The level decides whether one of its things falls: with its own weight or gravity of 0 it stays in the air, whatever its type says.
static void TestTheLevelKeepsAThingInTheAir() {
  for (const int kind : {0, 1, 2}) { // as its type; the level gives the gravity 0; the level gives the weight 0
    Scene scene;
    auto& thing = scene.Add({}, {0, 5, 0}, 1);
    auto type = std::make_shared<LinkedLevel::Type>(*thing.type);
    type->fallRadius = 0.5f;
    type->gravity = 1;
    type->mass = 40;
    type->isBall = true; // so it falls from the start
    thing.type = type;
    if (kind == 1)
      thing.gravity = 0;
    if (kind == 2)
      thing.mass = LinkedLevel::MassFrom(0);
    const std::size_t object = scene.level.objects.size() - 1;
    scene.log.floor = 0;
    scene.vexx.middle = {50, 1, 50}; // out of the way
    scene.Start();
    scene.Step(1 / 60.0f, 30);
    const float height = scene.links->Get(object).position[1];
    CHECK(kind == 0 ? height < 4.5f : height == 5);
  }
}

// A ball lies still until Vexx strikes it or runs into it. Then it rolls, and comes to rest.
static void TestBalls() {
  Scene scene;
  LinkedLevel::Type type;
  type.fallRadius = 0.4f;
  type.gravity = 1.5f;
  type.friction = 0.44f;
  type.elasticity = 0.7f;
  type.mass = 5;
  type.isBall = true;
  LinkedLevel::Object& ball = scene.Add({LinkOf(Cause("JHit"), {Sound(), Event("Release")}), LinkOf(Cause("Collided", {Value("types", 1)}), {Event("Release")})}, {10, 0.4f, 0});
  ball.type = std::make_shared<LinkedLevel::Type>(type);
  ball.heldFor = -1;
  ball.name = "Ball";
  scene.Add({LinkOf(Cause("Collided", {Words("n", "ball")}), {Sound()})}, {50, 0, 0}, 0);
  scene.log.floor = 0;
  scene.Start();
  scene.Step(1 / 60.0f, 60);
  const auto& now = scene.links->Get(2);
  CHECK(now.position == Vector({10, 0.4f, 0}));
  vexxed::LinkTrigger hit;
  hit.kind = vexxed::CauseKind::HitByVexx;
  LevelLinks::BallBlow blow{{8, 0.4f, 0}, {9.2f, 0.4f, 0}, 0.3f, 1, 6, 3, {1, 0, 0}};
  scene.links->StrikeBalls(blow, hit, scene.log); // too short
  CHECK(scene.log.sounds.empty());
  blow.to[0] = 9.5f;
  for (int i = 0; i < 2; ++i) // the second is the same blow
    scene.links->StrikeBalls(blow, hit, scene.log);
  CHECK(scene.log.sounds.size() == 1 && now.speed == Vector({6, 3, 0}));
  scene.Step(1 / 60.0f, 15);
  CHECK(now.position[0] > 11 && now.position[1] > 0.6f);
  scene.Step(1 / 60.0f, 600);
  const float rest = now.position[0];
  CHECK(rest > 12 && rest < 30 && now.position[1] < 0.45f && vector_math::Length({now.speed[0], 0, now.speed[2]}) < 0.01f);

  // What it falls on hears about it, if that is an object.
  scene.log.sounds.clear();
  scene.log.floorObject = 3;
  scene.Step();
  CHECK(scene.log.sounds == std::vector<std::size_t>({3}));
  scene.log.floorObject = LevelLinks::kNone;

  scene.vexx.middle = {rest - 0.5f, 0.5f, 0};
  scene.vexx.velocity = {8, 0, 0};
  scene.Step();
  scene.vexx.middle = {0, 0, 0};
  scene.vexx.velocity = {};
  scene.Step(1 / 60.0f, 30);
  CHECK(now.position[0] > rest + 1);
}

static void TestTakingOnce() {
  Scene scene;
  scene.Add({LinkOf(Cause("Taken"), {Sound(), CountOne(7), Event("Remove")})}, {10, 0, 0});
  scene.Add({LinkOf(Cause("Taken"), {Sound(), CountOne(7), Event("Remove")})}, {20, 0, 0}).scale = {3, 3, 3};
  scene.Add({LinkOf(Cause("Taken"), {Sound(), CountOne(7)})}, {10, 0, 0}).kinds = 0; // only for the eye: it is never taken
  scene.Start();
  scene.Step();
  scene.vexx.middle = {9.15f, 0, 0}; // 0.85 away: 0.3 of him and 0.5 of the pickup
  scene.Step();
  CHECK(scene.log.sounds.empty());
  scene.vexx.middle = {9.25f, 0, 0};
  scene.vexx.canTake = false; // for example because he is dead
  scene.Step();
  CHECK(scene.log.sounds.empty());
  scene.vexx.canTake = true;
  scene.Step(1 / 60.0f, 5);
  CHECK(scene.log.sounds.size() == 1 && scene.links->Get(2).isRemoved);
  scene.vexx.middle = {18.3f, 0, 0}; // a large one reaches further
  scene.Step(1 / 60.0f, 5);
  CHECK(scene.log.sounds.size() == 2);
  CHECK(scene.links->Saved("data\\history\\game.hst", 7) == 2);
}

static void TestStayingCollected() {
  Scene scene;
  // Without a file and a number, the event means the value that belongs to the heart itself. As in wraithheart.atr: one link for the
  // first time, and one for a heart that he already has, which leads him back to the hub.
  const auto own = [](int comparison) { return Event("lc_hist", {Words("h", ""), Value("n", 0), Value("c", comparison), Value("v1", 0)}); };
  scene.Add({LinkOf(Cause("Taken", {Value("cr", -1)}), {own(0), Sound(), Event("Solid", {Value("s", 0)}),
                                                        Event("Hist", {Words("hstf", ""), Value("itm", 0), Value("val", 1), Value("ed", 0.05)})}),
             LinkOf(Cause("Taken", {Value("cr", 10)}), {own(1), CountOne(85)})},
            {0, 0, 0}).own = {"data\\history\\hearts.hst", 5};
  scene.Start();
  scene.Step(1 / 60.0f, 2);
  CHECK(scene.log.sounds.size() == 1);
  scene.vexx.middle = {9, 0, 0};
  scene.Step(1 / 60.0f, 5);
  const LevelLinks::SavedValues saved = scene.links->Saved();
  CHECK(saved.count({"data\\history\\hearts.hst", 5}) == 1);
  CHECK(scene.links->Saved("data\\history\\game.hst", 85) == 0);

  scene.Start(saved); // the level begins again
  scene.vexx.middle = {0, 0, 0};
  scene.Step(1 / 60.0f, 5);
  CHECK(scene.log.sounds.size() == 1);
  CHECK(scene.links->Saved("data\\history\\game.hst", 85) == 1);
}

static void TestInstanceValues() {
  Scene scene;
  scene.level.objects[0].type = std::make_shared<LinkedLevel::Type>(LinkedLevel::Type{.file = "data\\levels\\a.atr"});
  const TextPart isTaken = Event("lc_iv", {Value("c", 0), Value("v1", 1)});
  scene.Add({LinkOf(Cause("Taken"), {Sound(), Event("InstV.", {Value("a", 0), Value("v", 1)}), Event("Remove")}),
             LinkOf(Cause("Setup"), {isTaken, Event("Remove")})},
            {0, 0, 0});
  scene.Add({LinkOf(Cause("Name", {Words("name", "forget")}), {Event("Hist", {Words("hstf", ""), Value("fnc", 14)})}),
             LinkOf(Cause("Setup"), {Event("Name.", {Value("targetid", 3), Words("name", "forget"), Value("ed", 1)})})}, {0, 0, 0}, 0);
  scene.Start();
  scene.Step(1 / 60.0f, 5);
  CHECK(scene.log.sounds.size() == 1);
  scene.Start(LevelLinks::SavedValues(scene.links->Saved())); // the same level again: it is not there any more
  scene.Step(1 / 60.0f, 5);
  CHECK(scene.log.sounds.size() == 1 && scene.links->Get(2).isRemoved);
  const std::string game = "data\\history\\game.hst";
  const LevelLinks::SavedValues passing{{{game, 7}, 0}, {{game, 53}, 1}};
  scene.links->SetPassingValues(&passing);
  for (const int item : {7, 9, 53})
    scene.links->SetSaved(game, item, 100);
  scene.Step(0.5f, 3); // now this is forgotten, and the shards with it, but not the hearts
  CHECK(scene.links->Saved(game, 7) == 0 && scene.links->Saved(game, 9) == 100 && scene.links->Saved(game, 53) == 1);
  scene.Start(LevelLinks::SavedValues(scene.links->Saved()));
  scene.Step(1 / 60.0f, 5);
  CHECK(scene.log.sounds.size() == 2);
}

static void TestSpares() {
  Scene scene;
  const TextPart spawn = Event("SpawnActor", {Words("actor", "$\\Data\\Actors\\Shard.atr"), Value("offsety", 2), Value("rkind", 1)});
  scene.Add({LinkOf(Cause("Setup"), {spawn}), LinkOf(Cause("Name", {Words("name", "more")}), {spawn})}, {5, 1, 0}, 0);
  for (int i = 0; i < 2; ++i)
    scene.Add({LinkOf(Cause("Setup"), {Sound()})}, {0, 0, 0}, LinkedLevel::kPickup, kShard).isSpare = true;
  scene.Start();
  CHECK(scene.links->Get(3).isRemoved && scene.links->Get(4).isRemoved);
  scene.Step();
  CHECK(scene.links->Get(3).IsDrawn() && scene.links->Get(4).isRemoved);
  CHECK(scene.links->Get(3).position == Vector({5, 3, 0}));
  CHECK(scene.log.sounds == std::vector<std::size_t>({3})); // it gets its Setup when it appears, the others do not
  scene.links->Spawn(kShard, {7, 0, 0}, scene.log);
  CHECK(scene.links->Get(4).position == Vector({7, 0, 0}));
  scene.links->Spawn(kShard, {8, 0, 0}, scene.log); // none is left: the oldest comes again
  CHECK(scene.links->Get(3).position == Vector({8, 0, 0}) && scene.links->Get(3).IsDrawn());
  CHECK(scene.log.sounds == std::vector<std::size_t>({3, 4, 3}));
  scene.links->Spawn("data\\nothing.atr", {8, 0, 0}, scene.log); // nothing happens
}

// The Block Puzzle: what Vexx breaks makes rubble, and a button turns the rubble into a new block at the same place.
static void TestBlockComesBack() {
  const std::string block = "data\\block.atr", rubble = "data\\rubble.atr";
  const auto make = [](const char* file) { return Event("SpawnActor", {Words("actor", file), Words("name", "rubble"), Value("rkind", 3)}); };
  const auto remove = [] { return Event("Remove", {}); };
  Scene scene;
  for (const float x : {5.0f, 7.0f}) // 2 and 3
    scene.Add({LinkOf(Cause("Name", {Words("name", "hit")}), {make("$\\Data\\Rubble.atr"), remove()}), LinkOf(Cause("Setup"), {Sound()})}, {x, 1, 0}, 257, block);
  for (int i = 0; i < 2; ++i) // 4 and 5
    scene.Add({LinkOf(Cause("Name", {Words("name", "reset")}), {make("$\\Data\\Block.atr"), remove()})}, {0, 0, 0}, 257, rubble).isSpare = true;
  scene.Start();
  scene.Step();
  const auto tell = [&](std::size_t object, const char* name) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::Name;
    trigger.name = name;
    scene.links->Tell(object, trigger, scene.log);
  };
  scene.log.sounds.clear();
  for (int round = 0; round < 2; ++round) { // it can be broken again
    tell(3, "hit");
    const std::size_t made = scene.links->Get(4).isRemoved ? 5 : 4;
    CHECK(scene.links->Get(3).isRemoved && !scene.links->Get(2).isRemoved && !scene.links->Get(made).isRemoved);
    CHECK(scene.links->Get(made).position == Vector({7, 1, 0}));
    tell(made, "reset");
    CHECK(scene.links->Get(made).isRemoved && scene.links->Get(3).IsSolid() && scene.links->Get(3).IsDrawn());
    CHECK(scene.links->Get(3).position == Vector({7, 1, 0}));
  }
  CHECK(scene.log.sounds == std::vector<std::size_t>({3, 3})); // it begins anew each time
}

// The heart for 100 shards: he leaves it there, and it is there again at his next visit, until he takes it.
static void TestLeftBehind() {
  std::vector<LevelLinks::LeftBehind> left;
  const auto visit = [&](bool makes, int saved) {
    Scene scene;
    const TextPart spawn = Event("SpawnActor", {Words("actor", "$\\Data\\Actors\\Shard.atr"), Value("offsety", 2), Value("rkind", 1)});
    const TextPart name = Event("Hist", {Value("es", 7), Words("hstf", "$\\Data\\History\\Hearts.hst"), Value("itm", 10), Value("fnc", 13)});
    scene.Add({LinkOf(Cause("Name", {Words("name", "more")}), {spawn, name, Event("jlspawn", {Value("es", 7)})})}, {5, 1, 0}, 0);
    scene.Add({}, {0, 0, 0}, LinkedLevel::kPickup, kShard).isSpare = true;
    scene.Start();
    scene.links->SetLeftBehind(&left);
    scene.links->SetSaved("data\\history\\hearts.hst", 10, saved);
    scene.Step();
    if (makes) {
      CHECK(scene.links->Get(3).isRemoved);
      LinkTrigger more;
      more.kind = CauseKind::Name;
      more.name = "more";
      scene.links->Tell(2, more, scene.log);
    }
    return std::pair(!scene.links->Get(3).isRemoved, scene.links->Get(3).position);
  };
  visit(true, 0);
  CHECK(left.size() == 1 && left[0].own.item == 10);
  CHECK(visit(false, 0) == std::pair(true, Vector{5, 3, 0}));
  CHECK(!visit(false, 1).first);

  // After a death the histories begin again, and with them this list (CJinxedGame::ResetHistories): else the heart would lie there
  // though he has not yet found the shards for it again.
  Scene scene;
  int others = 1; // the lists of the other levels
  scene.Add({LinkOf(Cause("Name", {Words("name", "died")}), {Event("Hist", {Words("hstf", ""), Value("fnc", 14)})})}, {5, 1, 0}, 0);
  scene.Start();
  scene.links->SetLeftBehind(&left, [&] { others = 0; });
  scene.Step();
  CHECK(left.size() == 1);
  LinkTrigger died;
  died.kind = CauseKind::Name;
  died.name = "died";
  scene.links->Tell(2, died, scene.log);
  scene.Step();
  CHECK(left.empty() && others == 0);
}

// A boulder that an event makes hurts Vexx, and a region below waits for the name that the event gave it.
static void TestBoulder() {
  static const char kBoulder[] = "data\\actors\\boulder.atr";
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("SpawnActor", {Words("actor", "$\\Data\\Actors\\Boulder.atr"), Words("name", "Falling")})})}, {0, 10, 0}, 0);
  auto& region = scene.Add({LinkOf(Cause("Entered", {Words("n", "Falling")}), {Sound(), Event("Remove", {Value("es", 1), Words("ea", "Falling")})})}, {0, -10, 0}, 0);
  auto box = std::make_shared<LinkedLevel::Type>(*region.type);
  box->code = "BoxRegion";
  region.type = box;
  region.scale = {4, 4, 4};
  region.place = PlaceObject(region.position, {}, region.scale);
  auto& boulder = scene.Add({}, {}, 0, kBoulder);
  auto type = std::make_shared<LinkedLevel::Type>(*boulder.type);
  type->model = "boulder.mtf";
  type->gravity = 2;
  type->touchBalls = {{{}, 1}};
  boulder.type = type;
  boulder.isSpare = true;
  boulder.harm.Apply(Group("actor_variables", {Value("ad_ty", 8), Value("ad_td", 1), Value("ad_rt", 3)}));
  scene.Start();
  scene.Step();
  CHECK(scene.links->Get(4).IsDrawn() && scene.log.hurts == 0);
  scene.Step(1 / 60.0f, 70); // it falls past him
  CHECK(scene.log.hurts == 1 && scene.log.sounds.empty() && scene.links->Get(4).IsDrawn());
  scene.Step(1 / 60.0f, 60);
  CHECK(scene.log.sounds.size() == 1 && scene.links->Get(4).isRemoved);
}

// A ball of fire follows Vexx, and bursts on what lies between.
static void TestTrackingFire() {
  static const char kFire[] = "data\\actors\\tracking.atr";
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("SpawnActor", {Words("actor", "$\\Data\\Actors\\Tracking.atr")})})}, {0, 10, 0}, 0);
  auto& fire = scene.Add({LinkOf(Cause("Setup"), {Event("Move", {Value("d", 6), Value("k", 2), Value("f", 1), Value("t", 60), Value("s", 4), Value("ok", 1)})}),
                          LinkOf(Cause("Collided"), {Sound(), Event("Remove")})}, {}, 0, kFire);
  auto type = std::make_shared<LinkedLevel::Type>(*fire.type);
  type->touchBalls = {{{}, 0.5f}};
  type->hitRadius = 0.5f;
  fire.type = type;
  fire.isSpare = true;
  scene.vexx.middle = {20, 10, 0};
  scene.Start();
  scene.Step(1 / 60.0f, 61);
  CHECK(std::fabs(scene.links->Get(3).position[0] - 4) < 0.2f); // 4 a second
  scene.vexx.middle = {20, 0, 0}; // he is below, and so is the ground
  scene.log.floor = 6;
  scene.Step(1 / 60.0f, 60);
  CHECK(!scene.links->Get(3).isRemoved);
  scene.Step(1 / 60.0f, 240);
  CHECK(scene.links->Get(3).isRemoved && scene.log.sounds.size() == 1);
}

// The Vexx of the scene in the hub: the animations of what is made must be loaded if its maker changes its mode.
static void TestModeOfMadeObject() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("SpawnActor", {Words("actor", "$\\Data\\Actors\\Actress.atr")}), Event("Change mode", {Value("es", 7), Words("new", "hub05")})})}, {}, 0);
  scene.Add({}, {}, 0, "data\\actors\\actress.atr").isSpare = true;
  scene.Add({}, {}, 0, "data\\actors\\other.atr").isSpare = true;
  const auto found = LevelLinks::FindModeChanges(scene.level);
  CHECK(found[3] && !found[4]);
}

// What a link moves stops at the ground, as fish do, and hears of it. Without a ball it goes through.
static void TestChangeStops() {
  for (const float radius : {0.5f, 0.0f}) {
    Scene scene;
    auto& fish = scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 1), Value("app", 1), Value("v", -10), Value("time", 1)})}),
                            LinkOf(Cause("Collided", {Value("types", 2)}), {Sound()})}, {0, 10, 0}, 0);
    auto type = std::make_shared<LinkedLevel::Type>(*fish.type);
    type->hitRadius = radius;
    fish.type = type;
    const std::size_t number = scene.level.objects.size() - 1;
    scene.log.floor = 6;
    scene.Start();
    scene.Step(1 / 60.0f, 90);
    const float height = scene.links->Get(number).position[1];
    CHECK(radius > 0 ? std::fabs(height - 6.5f) < 0.2f && !scene.log.sounds.empty() : std::fabs(height) < 0.1f && scene.log.sounds.empty());
  }
}

// A ball without weight, as in the game with the blocks: links give it a speed, and it comes back from what it meets.
static void TestFlyingBall() {
  Scene scene;
  auto& ball = scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 19), Value("v", -5)})})}, {0, 5, 0}, 1);
  auto type = std::make_shared<LinkedLevel::Type>(*ball.type);
  type->flyRadius = 0.5f;
  type->elasticity = 1;
  ball.type = type;
  const std::size_t number = scene.level.objects.size() - 1;
  scene.log.floor = 1;
  scene.Start();
  scene.Step(1 / 60.0f, 30);
  CHECK(std::fabs(scene.links->Get(number).position[1] - 2.5f) < 0.2f);
  scene.Step(1 / 60.0f, 30);
  CHECK(std::fabs(scene.links->Get(number).speed[1] - 5) < 0.01f && scene.links->Get(number).position[1] > 2.5f);
}

// Vexx sits on a cannon that moves, is not touched by it again, and gets off.
static void TestSeat() {
  Scene scene;
  scene.Add({LinkOf(Cause("Collided", {Value("types", 8)}), {Sound(), Event("Set", {Value("es", 2), Value("off", 128)}), Event("MachConn", {Value("es", 2)})}),
             LinkOf(Cause("Name", {Words("name", "Off")}), {Event("MachConn", {Value("es", 2), Value("a", 1)}), Event("Set", {Value("es", 2), Value("ed", 0.2), Value("on", 128)})}),
             LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 0), Value("app", 1), Value("v", 10), Value("time", 1)})})}, {0, 0, 0}, 1);
  const std::size_t cannon = scene.level.objects.size() - 1;
  scene.vexx.middle = {0, 1, 0};
  scene.vexx.touches.push_back({cannon, 8});
  scene.Start();
  scene.Step(1 / 60.0f, 60);
  CHECK(scene.log.sounds.size() == 1 && scene.log.order.isSeated && scene.log.order.passes);
  CHECK(scene.log.order.position && std::fabs((*scene.log.order.position)[0] - scene.links->Get(cannon).position[0]) < 0.3f);
  scene.vexx.touches.clear();
  vexxed::LinkTrigger off;
  off.kind = vexxed::CauseKind::Name;
  off.name = "Off";
  scene.links->Tell(cannon, off, scene.log);
  scene.log.order = {};
  scene.Step(1 / 60.0f, 2);
  CHECK(!scene.log.order.isSeated && scene.log.order.passes);
  scene.Step(1 / 60.0f, 20);
  scene.log.order = {};
  scene.Step();
  CHECK(!scene.log.order.passes);
}

// The event "Damage" of an object that is no creature
static void TestDamage() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("Damage", {Value("es", 2), Value("damage", 1)})})}, {}, 0);
  scene.Start();
  scene.Step();
  CHECK(scene.log.hurts == 1 && scene.log.healed == 0);
}

// An abyss hurts Vexx though its event only names itself, and a box can end all creatures of a level.
static void TestDamageOfAll() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("Damage", {Value("damage", 1), Value("kind", 9), Value("types", 8)}),
                                     Event("Damage", {Value("damage", 10000), Value("types", 32), Value("who", 2)}),
                                     Event("Damage", {Value("damage", 1), Value("types", 8), Value("radius", 1)})})}, {500, 0, 0}, 0);
  for (int i = 0; i < 2; ++i) {
    auto& one = scene.Add({}, {0, 0, 0}, 32, i == 0 ? "data\\actors\\puggle.atr" : "data\\actors\\stone.atr");
    auto type = std::make_shared<LinkedLevel::Type>(*one.type);
    if (i == 0)
      type->creature.emplace();
    one.type = type;
  }
  scene.Start();
  scene.Step();
  CHECK(scene.log.hurts == 1 && scene.log.lastKind == HarmKind::OtherFall); // he is not within 1 m of it
  CHECK(scene.log.hurtCreatures.size() == 1);
}

// Blades hurt the creature that touches them, and nobody else
static void TestDamageOfWhatTouches() {
  Scene scene;
  scene.Add({LinkOf(Cause("Collided", {Value("types", 32)}), {Event("Damage", {Value("damage", 1), Value("types", 32), Value("radius", 0.2), Value("who", 5)})})}, {}, 0);
  for (int i = 0; i < 2; ++i) {
    auto& one = scene.Add({}, {0, 0, 0}, 32, "data\\actors\\puggle.atr");
    auto type = std::make_shared<LinkedLevel::Type>(*one.type);
    type->creature.emplace();
    one.type = type;
  }
  CHECK(LevelLinks::FeelsCreatures(scene.level.objects[scene.level.objects.size() - 3]) && !LevelLinks::FeelsCreatures(scene.level.objects.back()));
  scene.Start();
  scene.Step();
  CHECK(scene.log.hurtCreatures.empty());
  const std::size_t creature = scene.level.objects.size() - 1;
  scene.links->TellTouch(creature - 2, creature, scene.log);
  scene.Step();
  CHECK(scene.log.hurts == 0 && scene.log.hurtCreatures == std::vector{creature});
}

// As when a Boulder Dasher lands
static void TestPushOfCreatures() {
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("Force impulse", {Value("types", 32), Value("frcx", 5), Value("frcy", 5), Value("frcz", 0), Value("rad", 4),
                                                             Value("cntr", 1), Value("edge", 0), Value("vdir", 1)})})}, {500, 0, 0}, 0);
  for (const float x : {502.0f, 510.0f}) {
    auto& one = scene.Add({}, {x, 0, 0}, 32, "data\\actors\\puggle.atr");
    auto type = std::make_shared<LinkedLevel::Type>(*one.type);
    type->creature.emplace();
    one.type = type;
  }
  scene.Start();
  scene.Step();
  CHECK(scene.log.pushes.size() == 1);
  if (!scene.log.pushes.empty()) {
    const Vector speed = scene.log.pushes.begin()->second;
    CHECK(std::fabs(speed[0] - 3.75f) < 0.001f && std::fabs(speed[1] - 3.75f) < 0.001f);
  }
}

// Rain stays before the camera until something with its name removes it.
static void TestAtCamera() {
  static const char kRain[] = "data\\actors\\rain.atr";
  Scene scene;
  scene.Add({LinkOf(Cause("Setup"), {Event("SpawnActor", {Value("es", 3), Words("actor", "$\\Data\\Actors\\Rain.atr"), Words("name", "rain")})}),
             LinkOf(Cause("Name", {Words("name", "stop")}), {Event("Remove", {Value("es", 21), Words("ea", "rain")})})}, {}, 0);
  scene.Add({}, {}, 0, kRain).isSpare = true;
  scene.vexx.eye = Vector{1, 2, 3};
  scene.Start();
  scene.Step();
  scene.vexx.eye = Vector{4, 5, 6};
  scene.vexx.eyeDegrees = {0, 90, 0};
  scene.Step();
  const auto& rain = scene.links->Get(3);
  CHECK(!rain.isRemoved && rain.position == Vector({4, 5, 6}) && rain.degrees == Vector({0, 90, 0}));
  LinkTrigger stop;
  stop.kind = CauseKind::Name;
  stop.name = "stop";
  scene.links->Tell(2, stop, scene.log);
  CHECK(scene.links->Get(3).isRemoved);
}

// CActor::HandleCollisionFromActor: every shape of a pickup that meets other objects takes it, also one that does not stop at the
// level. The health pickup has such a second one, 2 m around it. One that only stops at the level takes nothing.
static void TestWideBallOfAPickup() {
  for (const int kind : {0, 1, 2}) { // only the small ball; with the wide one; the wide one stops only at the level
    Scene scene;
    auto& health = scene.Add({LinkOf(Cause("Taken"), {Event("Remove")})}, {0, 0, 0}, LinkedLevel::kPickup);
    auto type = std::make_shared<LinkedLevel::Type>(*health.type);
    type->balls = {{{0, 0, 0}, 0.655f, LinkedLevel::ShapeFlags(0)}};
    if (kind != 0)
      type->balls.push_back({{0, 0, 0}, 2, LinkedLevel::ShapeFlags(kind)});
    health.type = type;
    scene.vexx.middle = {2.1f, 0, 0}; // his balls are 0.3 thick
    scene.Start();
    scene.Step();
    CHECK(scene.links->Get(2).isRemoved == (kind == 1));
    CHECK(scene.links->IsTouchedByVexx() == (kind == 1));
    scene.vexx.middle = {0.9f, 0, 0};
    scene.Step();
    CHECK(scene.links->Get(2).isRemoved);
  }
}

static void TestFallingHealth() {
  Scene scene;
  auto& health = scene.Add({LinkOf(Cause("Taken"), {Event("Damage", {Value("targetid", 1), Value("damage", -1)}), Event("Remove")}),
                            LinkOf(Cause("Collided", {Value("types", 3)}), {CountOne(9)})}, {0, 0, 0},
                           LinkedLevel::kPickup, LinkedLevel::kHealth);
  auto type = std::make_shared<LinkedLevel::Type>(*health.type);
  type->gravity = 1;
  health.type = type;
  health.isSpare = true;
  scene.log.floor = 0;
  scene.log.floorObject = 0; // the level: what hits it has hit the ground (its orbs then jump less high)
  scene.vexx.middle = {50, 0, 0};
  scene.Start();
  scene.links->Spawn(LinkedLevel::kHealth, {0, 3, 0}, scene.log);
  float lowest = 3, highestAfter = 0;
  for (int i = 0; i < 100; ++i) {
    scene.Step();
    const float height = scene.links->Get(2).position[1];
    if (height < lowest)
      lowest = height;
    else
      highestAfter = std::max(highestAfter, height);
  }
  CHECK(lowest > 0.4f && lowest < 0.7f); // half a meter is its radius
  CHECK(highestAfter > 2);               // it jumps up again
  CHECK(scene.links->Saved("data\\history\\game.hst", 9) > 0);
  scene.vexx.middle = scene.links->Get(2).position;
  scene.Step();
  CHECK(scene.log.healed == 1 && scene.links->Get(2).isRemoved);
}

// A health that stands in the level, and is not one that appears: its links throw it up at the start all the same, and it hops on
// the ground. After a bounce it goes on with the rest of its step and does not rest on the ground for a frame. Both as the health of
// the original does in the test level (tests/physics/health_rests).
static void TestThrownHealthOfTheLevel() {
  Scene scene;
  auto& health = scene.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 19), Value("v", 10)}), Event("ChCh", {Value("tach", 18), Value("v", 2)})})},
                           {0, 0.7f, 0}, LinkedLevel::kPickup, LinkedLevel::kHealth);
  auto type = std::make_shared<LinkedLevel::Type>(*health.type);
  type->gravity = 1.5f;
  type->balls = {{{0, 0, 0}, 0.655f, LinkedLevel::ShapeFlags(0)}};
  health.type = type;
  scene.log.floor = 0;
  scene.log.floorObject = 0;
  scene.vexx.middle = {50, 0, 0};
  scene.Start();
  float highest = 0, lowest = 10, before = 0.7f;
  int rests = 0;
  for (int i = 0; i < 200; ++i) {
    scene.Step();
    const float height = scene.links->Get(2).position[1];
    highest = std::max(highest, height);
    lowest = std::min(lowest, height);
    rests += i > 30 && height == before;
    before = height;
  }
  CHECK(highest > 3.5f && highest < 4.5f); // 10 m/s up against 14.7 m/s2
  CHECK(lowest > 0.6f);                    // it never goes into the ground
  CHECK(rests == 0);
  CHECK(scene.links->Get(2).position[0] > 1);
}

// 100th shard spawns a Wraith Heart (left behind via jlspawn), and an extra life (freeman) adds a life.
static void TestShardHeartAndExtraLife() {
  static const char kHeart[] = "data\\actors\\pickups\\wraithheart\\wraithheart.atr";
  static const char kFreeman[] = "data\\actors\\pickups\\freeman\\freeman.atr";
  static const std::string kGameSaved = "data\\history\\game.hst";
  Scene scene;
  const TextPart spawnHeart = Event("SpawnActor", {Words("actor", "$\\Data\\Actors\\Pickups\\WraithHeart\\WraithHeart.atr"), Value("offsety", 3), Value("rkind", 1)});
  // Object 2: 100th shard increments game,7 (shards) and removes itself.
  scene.Add({LinkOf(Cause("Taken"), {CountOne(7), Event("Remove")})}, {2, 0, 0}, LinkedLevel::kPickup, kShard);
  // Object 3: spare Wraith Heart.
  auto& spareHeart = scene.Add({LinkOf(Cause("Taken"), {CountOne(9), Event("Remove")})}, {}, LinkedLevel::kPickup, kHeart);
  spareHeart.isSpare = true;
  // Object 4: extra life (freeman) increments game,1 (lives).
  scene.Add({LinkOf(Cause("Taken"), {CountOne(1), Event("Remove")})}, {5, 0, 0}, LinkedLevel::kPickup, kFreeman);
  // Object 5: level controller spawns a Wraith Heart via SpawnActor + Hist(fnc=13) + jlspawn when shards reach 100.
  const TextPart assignHeartId = Event("Hist", {Value("es", 7), Words("hstf", "$\\Data\\History\\Hearts.hst"), Value("itm", 10), Value("fnc", 13)});
  scene.Add({LinkOf(Cause("History", {Words("hstf", kGame), Value("itm", 7), Value("comp", 0), Value("val", 100)}),
                    {spawnHeart, assignHeartId, Event("jlspawn", {Value("es", 7)})})},
            {2, 0, 0}, 0);
  std::vector<LevelLinks::LeftBehind> leftBehind;
  scene.Start({{{kGameSaved, 1}, 5}, {{kGameSaved, 7}, 99}, {{kGameSaved, 9}, 0}});
  scene.links->SetLeftBehind(&leftBehind);
  const auto moveVexx = [&](const Vector& pos) {
    scene.vexx.middle = pos;
    scene.vexx.place = PlaceObject(pos, {}, {1, 1, 1});
  };
  moveVexx({0, 0, 0});
  scene.Step();
  CHECK(scene.links->Get(3).isRemoved && leftBehind.empty());
  // Collect the 100th shard -> Wraith Heart spawns and is recorded in leftBehind.
  moveVexx({2, 0, 0});
  scene.Step();
  CHECK(scene.links->Saved(kGameSaved, 7) == 100);
  CHECK(!scene.links->Get(3).isRemoved && leftBehind.size() == 1);
  // Collect the spawned Wraith Heart.
  moveVexx(scene.links->Get(3).position);
  scene.Step();
  CHECK(scene.links->Saved(kGameSaved, 9) == 1 && scene.links->Get(3).isRemoved);
  // Collect the extra life (freeman) -> lives goes from 5 to 6.
  moveVexx({5, 0, 0});
  scene.Step();
  CHECK(scene.links->Saved(kGameSaved, 1) == 6 && scene.links->Get(4).isRemoved);
}

// The build on GitHub shows the last of these lines if the program crashes.
#define RUN(test) (std::printf("begins %s\n", #test), test())

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0); // else a crash loses what was printed
  RUN(TestFlyingBall);
  RUN(TestSeat);
  RUN(TestCarried);
  RUN(TestLooseThingsRide);
  RUN(TestTheLevelKeepsAThingInTheAir);
  RUN(TestBalls);
  RUN(TestTakingOnce);
  RUN(TestTrackingFire);
  RUN(TestModeOfMadeObject);
  RUN(TestAtCamera);
  RUN(TestDamage);
  RUN(TestDamageOfAll);
  RUN(TestChangeStops);
  RUN(TestDamageOfWhatTouches);
  RUN(TestPushOfCreatures);
  RUN(TestTargets);
  RUN(TestStayingCollected);
  RUN(TestInstanceValues);
  RUN(TestSpares);
  RUN(TestBlockComesBack);
  RUN(TestLeftBehind);
  RUN(TestBoulder);
  RUN(TestWideBallOfAPickup);
  RUN(TestFallingHealth);
  RUN(TestThrownHealthOfTheLevel);
  RUN(TestShardHeartAndExtraLife);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
