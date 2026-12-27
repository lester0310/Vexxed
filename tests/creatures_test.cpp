// Checks how creatures behave and are hit, on a made-up floor. Needs no game files.
#include "creature_builder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)
static bool Near(float a, float b, float most = 0.02f) { return std::fabs(a - b) <= most; }

static CreatureSettings Podling() {
  auto settings = CreatureSettings::Read(
      Actor("Creature: Podling",
            {Value("health", 3), Value("tspeed", 300), Value("vva", 90), Value("led", 40), Value("pad", 8), Value("cit", 1), Value("cpt", 10),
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

// The repeated stabs: he holds the creature that he has struck in front of him, and it dies only after the last one.
static void TestStabs() {
  Play play(Floor(60));
  auto settings = Podling();
  settings.radius = 0.4f;
  settings.health = 1.5f;
  const std::size_t one = play.all.Add(settings, {0, 0.4f, -1}, 0), other = play.all.Add(settings, {0.3f, 0.4f, 0.5f}, 0);
  play.prey.position = {0, Vexx::kSole, 0};
  Blow blow;
  blow.kind = AttackKind::Slash1;
  blow.from = blow.to = {0, 0.4f, -1.2f};
  blow.radius = 0.5f;
  blow.back = 4;
  blow.number = 1;
  play.all.Strike(blow);
  play.Run(0.1f);
  CHECK(play.all.Get(one).Mode() == Mode::Stunned && play.all.Get(one).health == 0.5f && play.all.Get(other).health == 1.5f);
  play.prey.isStabbing = true;
  blow.radius = 5; // the other one would be hit, too
  for (int i = 0; i < 4; ++i) {
    ++blow.number;
    play.all.Strike(blow);
    play.Run(0.3f);
    CHECK(play.all.Get(one).Mode() == Mode::StunnedByFury);
    CHECK(Near(play.all.Get(one).position[2], -0.8f, 0.05f) && Near(play.all.Get(one).position[0], 0, 0.05f));
  }
  CHECK(play.all.Get(one).health <= 0 && play.all.Get(other).health == 1.5f && play.Count(Kind::Died) == 0);
  blow.kind = AttackKind::Slash3;
  blow.back = 6;
  blow.up = 5;
  ++blow.number;
  play.all.Strike(blow);
  play.Run(0.1f);
  CHECK(play.all.Get(one).Mode() == Mode::StunnedFar);
  play.Run(3);
  CHECK(play.Count(Kind::Died) == 1);
  // He can catch one in the air, too.
  Play air(Floor(60));
  const std::size_t flying = air.all.Add(settings, {0, 0.4f, -1}, 0);
  air.prey.position = play.prey.position;
  air.prey.isStabbing = false;
  blow.kind = AttackKind::Slash1;
  blow.number = 1;
  air.all.Strike(blow);
  air.Run(0.05f);
  blow.kind = AttackKind::Kick;
  blow.number = 2;
  air.all.Strike(blow);
  air.Run(0.05f);
  CHECK(air.all.Get(flying).Mode() == Mode::StunnedHigh);
  air.prey.isStabbing = true;
  blow.kind = AttackKind::Slash1;
  blow.number = 3;
  air.all.Strike(blow);
  air.Run(0.05f);
  CHECK(air.all.Get(flying).Mode() == Mode::StunnedByFury);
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
  CHECK(play.all.Get(0).StunCount() == 1);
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

// A Flymbee never attacks somebody who looks at it before it has gone around him. From behind it often attacks at once.
static void TestCircles() {
  int firstAttacks[2] = {};
  for (const bool looks : {false, true})
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
      const auto settings = CreatureSettings::Read(Actor("Creature: Flymbee", {Value("smtype", 384), Value("ctpd", 1), Value("ctst", 1), Value("ctap", 1), Value("capt", 30), Value("cpt", 10), Value("led", 40), Value("pad", 10), Value("cit", 0.1), Value("catt", 30),
          Value("cflt", 0.5), Value("fspeed", 4), Value("tspeed", 360), Value("capd", 3), Value("vva", 360)}, {ModeOf("idle", false), ModeOf("approach", true), ModeOf("attack", false)}), nullptr, 1);
      CHECK(settings.has_value());
      Play play(Floor(60));
      play.all.Add(*settings, {0, 2, 0}, 0);
      play.prey.position = {0, Vexx::kSole, -8};
      play.prey.yaw = looks ? 3.1415927f : 0; // it is at +z of him
      for (std::uint32_t i = 0; i < seed; ++i) // far away; they only make other numbers come
        play.all.Add(Podling(), {25, 0.5f, 25}, 0);
      const Creature& one = play.all.Get(0);
      CreatureMode before = one.Mode();
      for (int i = 0; i < 1200 && one.Mode() != CreatureMode::Flank && one.Mode() != CreatureMode::Attack; ++i) {
        before = one.Mode();
        play.Run(1.0f / 60);
      }
      CHECK(before == CreatureMode::Approach);
      firstAttacks[looks] += one.Mode() == CreatureMode::Attack;
    }
  CHECK(firstAttacks[1] == 0 && firstAttacks[0] > 3 && firstAttacks[0] < 17);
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

// What all kinds have in common: it feels Vexx behind it but does not look up far, jumps back when he strikes, and leaves him alone for a
// while after it has hurt him.
static void TestSenses() {
  CreatureSettings settings = Podling();

  const auto meet = [&](const Vector& place) {
    Play play(Floor(60));
    play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.prey.position = place;
    play.Run(0.5f);
    return play.Had(Mode::Alert);
  };
  CHECK(meet({0, Vexx::kSole, 8}) && !meet({0, 10, -8}) && !meet({0, Vexx::kSole, 21}));

  settings.evadeChance = 1;
  settings.evadeDistance = 3;
  settings.evade = {1, 0};
  settings.evades = 1u << 3; // only an uppercut
  settings.clips[static_cast<std::size_t>(Mode::Evade)] = settings.clips[static_cast<std::size_t>(Mode::Idle)];
  CHECK(settings.Can(Mode::Evade));
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -2.8f};
  play.Run(0.1f);
  CHECK(play.all.Get(0).Mode() == Mode::Alert);
  play.prey.attack = 1;
  play.prey.attackKind = AttackKind::Slash1;
  play.Run(0.05f);
  CHECK(!play.Had(Mode::Evade));
  play.prey.attack = 2;
  play.prey.attackKind = AttackKind::Uppercut;
  play.Run(0.05f);
  CHECK(play.all.Get(0).Mode() == Mode::Evade);

  settings.evadeChance = 0;
  Play safe(Floor(60));
  safe.all.Add(settings, {0, 0.5f, 0}, 0);
  safe.prey.position = {0, Vexx::kSole, -1.2f};
  safe.prey.canBeHurt = false;
  safe.Run(4);
  CHECK(safe.Had(Mode::Alert) && !safe.Had(Mode::Attack) && (safe.Had(Mode::Taunt) || safe.Had(Mode::Idle)));
}

// Two that come for Vexx from the same side do not end in the same place, and one that lands on another slides off.
static void TestKeepApart() {
  Play play(Floor(60));
  const CreatureSettings settings = Podling();
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.all.Add(settings, {0.2f, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, 30};
  play.Run(1);
  const float reach = 2 * settings.radius;
  CHECK(Length(play.all.Get(0).position - play.all.Get(1).position) > reach * 0.9f);

  Play other(Floor(60));
  other.all.Add(settings, {0, 0.5f, 0}, 0);
  other.all.Add(settings, {0.05f, 0.5f + reach, 0}, 0);
  other.prey.position = {0, Vexx::kSole, 30};
  other.Run(3);
  CHECK(other.all.Get(0).onGround && other.all.Get(1).onGround && Near(other.all.Get(1).position[1], 0.5f, 0.06f));
}

// One that flies looks ahead, and does not touch the wall.
static void TestFlyAround() {
  CreatureSettings settings = Podling();
  settings.flies = true;
  settings.obstacleDistance = 2;
  settings.obstacleRadius = 0.4f;
  settings.groundDistance = 1;
  settings.clips[static_cast<std::size_t>(Mode::TurnAway)] = settings.clips[static_cast<std::size_t>(Mode::Approach)];
  Play play(Floor(60, true)); // a wall at -4
  play.all.Add(settings, {0, 1.2f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -9};
  float farthest = 0;
  for (int i = 0; i < 40; ++i) {
    play.Run(0.1f);
    farthest = std::min(farthest, play.all.Get(0).position[2]);
  }
  CHECK(play.Had(Mode::Approach) && play.Had(Mode::TurnAway) && farthest > -4 + settings.radius + 0.1f);
  CHECK(play.all.Get(0).position[1] > 1.3f); // it was too close to the ground
}

// The cheats, as creatures feel them
static void TestCheats() {
  const auto settings = CreatureSettings::Read(Actor("Creature: Flymbee", {Value("smtype", 384), Value("ctpd", 1), Value("ctst", 1), Value("cit", 1)}, {ModeOf("idle", false)}), nullptr, 1);
  const auto hurts = [&](auto change) {
    Play play(Floor(60));
    play.all.Add(*settings, {0, 0.7f, 0}, 0);
    play.prey.position = {0.6f, Vexx::kSole, 0};
    change(play);
    play.Run(0.1f);
    return play.Count(Kind::Hurt);
  };
  CHECK(hurts([](Play&) {}) == 1);
  CHECK(hurts([](Play& play) { play.prey.isInvincible = true; }) == 0);
  CHECK(hurts([](Play& play) { play.prey.passes = true; }) == 0);
  CHECK(hurts([](Play& play) { play.all.SetBrainDead(true); }) == 1); // its touch still hurts

  // Without a brain it falls and is hit, but does not walk or see him.
  Play play(Floor(60));
  play.all.SetBrainDead(true);
  const std::size_t one = play.all.Add(Podling(), {0, 2, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -3};
  play.Run(3);
  const Creature& body = play.all.Get(one);
  CHECK(body.onGround && Near(body.position[1], 0.5f, 0.05f) && Near(body.position[0], 0, 0.01f) && Near(body.position[2], 0, 0.01f));
  CHECK(!play.Had(Mode::Alert) && !play.Had(Mode::Approach) && !play.Had(Mode::Attack));
  Blow blow;
  blow.from = blow.to = body.position;
  blow.damage = 100;
  blow.number = 1;
  play.all.Strike(blow);
  play.Run(5);
  CHECK(play.Count(Kind::Died) == 1 && !play.all.Get(one).IsGone()); // what it does never ends
}

int main() {
  TestCheats();
  TestFlyAround();
  TestKeepApart();
  TestSenses();
  TestSettings();
  TestLife();
  TestStabs();
  TestCarry();
  TestHits();
  TestTouch();
  TestCircles();
  TestPlaces();
  TestVexx();
  if (failures == 0)
    std::puts("All tests passed.");
  return failures == 0 ? 0 : 1;
}
