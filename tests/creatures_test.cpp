// Checks how creatures behave and are hit, on a made-up floor. Needs no game files.
#include "creatures/creatures.hpp"
#include "link_builder.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;
using Kind = Creature::Event::Kind;
using Mode = CreatureMode;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)
static bool Near(float a, float b, float most = 0.02f) { return std::fabs(a - b) <= most; }

static SolidWorld Floor(float half, bool withWall = false) {
  CollisionMesh mesh;
  const auto add = [&](const Vector& a, const Vector& b, const Vector& c, const Vector& d) {
    const auto first = static_cast<std::uint32_t>(mesh.corners.size());
    mesh.corners.insert(mesh.corners.end(), {a, b, c, d});
    const Vector normal = Direction(Cross(b - a, c - a), {});
    mesh.faces.push_back({{first, first + 1, first + 2}, normal, 0});
    mesh.faces.push_back({{first, first + 2, first + 3}, normal, 0});
  };
  add({-half, 0, half}, {half, 0, half}, {half, 0, -half}, {-half, 0, -half});
  if (withWall)
    add({-half, -1, -4}, {half, -1, -4}, {half, 9, -4}, {-half, 9, -4});
  CollisionMesh::Node node{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, static_cast<std::uint32_t>(mesh.faces.size())};
  for (std::uint32_t i = 0; i < mesh.faces.size(); ++i)
    mesh.faceLists.push_back(i);
  mesh.nodes = {node};
  SolidWorld world;
  world.Place(world.AddMesh(std::move(mesh)), kNoChange);
  return world;
}

static TextPart ModeOf(const std::string& name, bool once) {
  return Group("mode", {Group("anim", {Words("anim_file", "Data\\" + name + ".anm"), Value("play", once ? 1 : 0)})}, name);
}
static TextPart Actor(const std::string& code, Parts variables, Parts modes) {
  return Group("actor", {Words("actor_code", code), Group("actor_variables", std::move(variables)), Group("modes", std::move(modes)),
                         Group("cols", {Group("coll", {{"pos", "", {0, 0, 0}, {}}, {"size", "", {1, 1, 1}, {}}}, "Body")})});
}
static CreatureSettings Podling() {
  auto settings = CreatureSettings::Read(
      Actor("Creature: Podling",
            {Value("health", 3), Value("tspeed", 300), Value("hva", 90), Value("led", 40), Value("pad", 8), Value("cit", 1), Value("cpt", 10),
             Value("calt", -1), Value("cadt", 10), Value("capt", 60), Value("capd", 2.5), Value("catt", -1), Value("ctat", 2), Value("cstt", -1),
             Value("ccbsf", 1), Value("ccbsh", 1), Value("cccdd", 2), Value("smstep", 0.25), Value("pbmys", 0.7)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("alert", true), ModeOf("approach", false), ModeOf("attack", true),
             ModeOf("stunned", true), ModeOf("stunnedfar", false), ModeOf("stunnedhigh", false), ModeOf("return", false), ModeOf("die", true),
             ModeOf("taunt", false), ModeOf("turnawayfromobstacle", false)}),
      nullptr, 1);
  CHECK(settings.has_value());
  for (const Mode mode : {Mode::Patrol, Mode::Approach, Mode::Return, Mode::TurnAway}) // three units a second
    for (auto& clip : settings->clips[static_cast<std::size_t>(mode)])
      clip.way = {{0, 0, 0}, {0, 0, -3}};
  return *settings;
}

struct Play {
  Creatures all{7};
  SolidWorld world;
  Prey prey;
  std::vector<Creatures::Event> events;

  explicit Play(SolidWorld floor) : world(std::move(floor)) { prey.position = {0, Vexx::kSole, -200}; }
  void Run(float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60 + 0.5f); ++i)
      for (const auto& event : all.Update(1.0f / 60, world, &prey, [](std::size_t) { return true; }))
        events.push_back(event);
  }
  std::ptrdiff_t Count(Kind kind) const { return std::count_if(events.begin(), events.end(), [&](const auto& event) { return event.kind == kind; }); }
  bool Had(Mode mode) const {
    return std::any_of(events.begin(), events.end(), [&](const auto& event) { return event.kind == Kind::ModeChange && event.to == mode; });
  }
};

static void TestSettings() {
  const TextPart own = Group("actor_variables", {Value("health", 5)});
  const TextPart actor = Actor("Creature: Puggle", {Value("health", 3), Value("catt", -1), Value("cnb_s1", 0.9)}, {ModeOf("Attack", true), ModeOf("Idle", false)});
  const auto settings = CreatureSettings::Read(actor, &own, 2);
  CHECK(settings && settings->species == Species::Puggle);
  CHECK(settings->health == 5 && settings->radius == 1);
  CHECK(settings->Can(Mode::Attack) && !settings->Can(Mode::Idle) && !settings->Can(Mode::Approach)); // it has no time for Idle
  CHECK(Near(settings->back[1], 0.9f) && Near(settings->back[2], 0.7f));
  CHECK(!CreatureSettings::Read(Actor("Creature: Unknown", {}, {}), nullptr, 1));
  CHECK(FindCreatureMode("StunRecover") == Mode::StunRecover && NameOf(Mode::Missed) == "missed");
}

static void TestLife() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Podling(), {0, 1, 0}, 0);
  play.prey.position = {0, Vexx::kSole, 30}; // behind it, and too far away to be seen
  play.Run(30);
  const Creature& body = play.all.Get(one);
  CHECK(body.onGround && Near(body.position[1], 0.5f, 0.05f));
  CHECK(play.Had(Mode::Patrol) && !play.Had(Mode::Alert));
  CHECK(Length(body.position) < 14);
  // Now it sees him, follows him and attacks.
  play.events.clear();
  play.prey.position = body.position + Vector{0, 0.12f, 0} + Vector{-std::sin(body.yaw), 0, -std::cos(body.yaw)} * 8;
  play.Run(6);
  CHECK(play.Had(Mode::Alert) && play.Had(Mode::Approach) && play.Had(Mode::Attack));
  // He is gone: it goes home.
  play.prey.isThere = false;
  play.Run(20);
  CHECK(play.Had(Mode::Return) && Length(body.position) < 14);
}

// A link of the game pushes a Podling forward while it attacks. A wall must stop it.
static void TestCarry() {
  Play play(Floor(60, true)); // the wall is at -4
  auto settings = Podling();
  settings.radius = 0.4f;
  const std::size_t one = play.all.Add(settings, {0, 0.4f, -3}, 0);
  const Creature& body = play.all.Get(one);
  play.prey.position = {0, Vexx::kSole, 5};
  play.prey.isThere = false;
  float lowest = 1, furthest = 0;
  for (int i = 0; i < 120; ++i) {
    play.all.Carry(one, {0, 0, -0.03f});
    play.Run(1.0f / 60);
    lowest = std::min(lowest, body.position[1]);
    furthest = std::min(furthest, body.position[2]);
  }
  CHECK(furthest < -3.3f && furthest > -3.7f);
  CHECK(lowest > 0.35f && body.onGround);
  // One that is far away does not step, but is moved.
  play.prey.position = {0, Vexx::kSole, 500};
  const float before = body.position[0];
  play.all.Carry(one, {0.5f, 0, 0});
  play.Run(1.0f / 60);
  CHECK(Near(body.position[0], before + 0.5f));
}

static void TestHits() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Podling(), {0, 0.5f, 0}, 0);
  const Creature& body = play.all.Get(one);
  play.prey.position = {0, Vexx::kSole, 1.5f}; // he looks at it
  Blow blow;
  blow.from = blow.to = {0, Vexx::kSole, 0.5f};
  blow.back = 4;
  blow.up = 6;
  blow.number = 1;
  play.all.Strike(blow);
  play.all.Strike(blow); // the same attack
  play.Run(1.0f / 60);
  CHECK(play.Count(Kind::Hit) == 1 && Near(body.health, 2));
  CHECK(play.Had(Mode::Stunned) && body.velocity[2] < 0 && body.velocity[1] > 0);
  // A miss
  blow.number = 2;
  blow.from = blow.to = {5, 1, 5};
  play.all.Strike(blow);
  play.Run(1.0f / 60);
  CHECK(play.Count(Kind::Hit) == 1);
  // Upwards; it does not die before it lands.
  play.prey.position = body.position + Vector{0, 0, 40};
  blow.number = 3;
  blow.kind = AttackKind::Uppercut;
  blow.damage = 5;
  blow.up = 10;
  blow.from = blow.to = body.position;
  play.all.Strike(blow);
  play.Run(0.5f);
  CHECK(body.Mode() == Mode::StunnedHigh && body.position[1] > 2 && play.Count(Kind::Died) == 0);
  play.Run(5);
  CHECK(play.Count(Kind::Died) == 1 && play.Count(Kind::Gone) == 1 && body.IsGone());
}

static void TestTouch() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Podling(), {0, 0.5f, 0}, 0);
  play.prey.position = {0, 1.5f, 0}; // on its head
  play.Run(0.1f);
  CHECK(play.Count(Kind::Bounced) > 0 && play.all.Get(one).height < 1);
  play.events.clear();
  play.prey.position = {0.6f, Vexx::kSole, 0};
  play.Run(1.0f / 60);
  CHECK(play.Count(Kind::Pushed) == 1 && play.Count(Kind::Hurt) == 0);

  // A Flymbee hurts, but not somebody who was just hurt.
  auto settings = CreatureSettings::Read(Actor("Creature: Flymbee", {Value("smtype", 384), Value("ctpd", 1), Value("ctst", 1), Value("cit", 1)}, {ModeOf("idle", false)}), nullptr, 1);
  CHECK(settings && settings->flies);
  Play other(Floor(60));
  other.all.Add(*settings, {0, 0.7f, 0}, 0);
  other.prey.position = {0.6f, Vexx::kSole, 0};
  other.prey.canBeHurt = false;
  other.Run(0.1f);
  CHECK(other.Count(Kind::Hurt) == 0);
  other.prey.canBeHurt = true;
  other.Run(0.1f);
  CHECK(other.Count(Kind::Hurt) == 1);
}

// It does not walk off its floor, or through a wall.
static void TestPlaces() {
  Play island(Floor(3));
  const std::size_t one = island.all.Add(Podling(), {0, 0.5f, 0}, 0);
  island.prey.position = {0, Vexx::kSole, 30};
  island.Run(60);
  CHECK(!island.all.Get(one).IsGone() && island.all.Get(one).position[1] > 0.4f);
  Play room(Floor(20, true));
  const std::size_t two = room.all.Add(Podling(), {0, 0.5f, 0}, 0);
  room.prey.position = {0, Vexx::kSole, 30};
  for (int i = 0; i < 600; ++i) {
    room.Run(0.1f);
    if (room.all.Get(two).position[2] < -3.6f) {
      CHECK(!"it is in the wall");
      break;
    }
  }
}

static void TestVexx() {
  const SolidWorld world = Floor(60);
  VexxSettings settings;
  Vexx vexx;
  vexx.position = {0, Vexx::kSole + 0.01f, 0};
  const auto run = [&](float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
      vexx.Step(settings, world, {}, 0);
  };
  run(1);
  CHECK(vexx.onGround);
  vexx.Hurt(settings, {0, 0, -1}, 0.5f); // from the front
  CHECK(vexx.health == 5 && !vexx.CanBeHurt() && vexx.action == Vexx::Action::FlinchBackwards);
  vexx.Hurt(settings, {0, 0, -1}, 1);
  CHECK(vexx.health == 5);
  run(1);
  CHECK(vexx.action == Vexx::Action::Idle && vexx.position[2] > 1 && vexx.position[2] < 2 && Near(vexx.yaw, 0));
  run(3);
  CHECK(vexx.CanBeHurt());
  vexx.Hurt(settings, {}, 1, Vector{0, 5, 4});
  CHECK(vexx.action == Vexx::Action::KnockedBack);
  run(5);
  CHECK(vexx.action == Vexx::Action::Idle && vexx.health == 4);
  vexx.Bounce(settings, false);
  float highest = 0;
  for (int i = 0; i < 60; ++i) {
    run(1.0f / 60 + 0.0001f);
    highest = std::max(highest, vexx.position[1]);
  }
  CHECK(highest > Vexx::kSole + 1);
  run(2);
  vexx.Hurt(settings, {}, 100);
  CHECK(vexx.IsDying() && !vexx.hasDied);
  run(3);
  CHECK(vexx.hasDied);
}

int main() {
  TestSettings();
  TestLife();
  TestCarry();
  TestHits();
  TestTouch();
  TestPlaces();
  TestVexx();
  if (failures == 0)
    std::puts("All tests passed.");
  return failures == 0 ? 0 : 1;
}
