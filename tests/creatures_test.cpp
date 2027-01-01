// Checks how creatures behave and are hit, on a made-up floor. Needs no game files.
#include "creature_builder.hpp"
#include "files/level.hpp"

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

// A slash stuns a creature, and it forgets him: one without a mode to recover in stands idle after it and must notice him again
// before it attacks, as the first time. Between two slashes and the blow on the ground, this is the time that he has.
static void TestForgetsWhenStunned() {
  auto settings = Podling();
  settings.stunned = {0.5f, 0};
  settings.alert = {1, 0};
  for (const bool recovers : {false, true}) {
    settings.recover = recovers ? CreatureSettings::Seconds{0.5f, 0} : CreatureSettings::Seconds{};
    if (recovers)
      settings.clips[static_cast<std::size_t>(Mode::Recover)] = settings.clips[static_cast<std::size_t>(Mode::Alert)];
    Play play(Floor(60));
    const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, -2}; // in front of it
    play.Run(0.1f);
    Blow blow;
    blow.from = blow.to = {0, Vexx::kSole, -0.5f};
    blow.number = 1;
    play.all.Strike(blow);
    play.Run(0.1f);
    CHECK(play.all.Get(one).Mode() == Mode::Stunned);
    play.events.clear();
    play.Run(0.6f);
    if (recovers) {
      CHECK(play.Had(Mode::Recover) && !play.Had(Mode::Idle));
      continue;
    }
    CHECK(play.Had(Mode::Idle) && play.all.Get(one).Mode() == Mode::Alert && !play.Had(Mode::Approach) && !play.Had(Mode::Attack));
    play.Run(0.7f);
    CHECK(play.all.Get(one).Mode() == Mode::Alert);
    play.Run(0.5f);
    CHECK(play.Had(Mode::Approach) || play.Had(Mode::Attack));
  }
}

// A blow that pushes away from Vexx pushes along the line from his middle to the creature, in space: what stands lower than his
// middle is also pushed down, and rises less (CPlayerAttack::BounceVictimBack; the third slash lifts a Puggle of the original
// with 4.9 m/s and not 6). One that pushes where he looks keeps its whole lift.
static void TestPushInSpace() {
  constexpr float kHigher = 1; // he stands on something
  float below = 0;             // the creature, below his middle
  const auto speed = [&](Blow::Way way) {
    auto settings = Podling();
    settings.health = 10;
    settings.back[static_cast<std::size_t>(AttackKind::Slash3)] = settings.up[static_cast<std::size_t>(AttackKind::Slash3)] = 1;
    Play play(Floor(60));
    const std::size_t one = play.all.Add(settings, {0, 0.5f, -2}, 0);
    play.prey.position = {0, Vexx::kSole + kHigher, 0};
    play.prey.yaw = 0; // he looks at it
    play.Run(0.05f);
    below = play.prey.position[1] - play.all.Get(one).position[1];
    Blow blow;
    blow.kind = AttackKind::Slash3;
    blow.way = way;
    blow.from = blow.to = {0, Vexx::kSole, -1.8f};
    blow.back = 5;
    blow.up = 6;
    blow.number = 1;
    play.all.Strike(blow);
    play.Run(Creature::kStep); // one step, in which it also falls a little
    return play.all.Get(one).velocity;
  };
  const Vector ahead = speed(Blow::Way::Forward), away = speed(Blow::Way::FromVexx);
  const auto flat = [](const Vector& one) { return std::hypot(one[0], one[2]); };
  const float length = std::hypot(2.0f, below);
  CHECK(below > 1 && ahead[1] > 5.7f && ahead[1] < 6 && std::fabs(flat(ahead) - 5) < 0.01f);
  CHECK(std::fabs(ahead[1] - away[1] - 5 * below / length) < 0.05f && std::fabs(flat(away) - 5 * 2 / length) < 0.05f);
}

// It stands on slopes of up to 60 degrees. On a steeper one it finds no ground and slips down.
static void TestSteepGround() {
  const auto stands = [](float degrees) {
    Play play(Floor(60));
    play.world.Move(0, PlaceObject({0, 0, 0}, {0, 0, degrees}, {1, 1, 1}));
    const std::size_t one = play.all.Add(Podling(), {0, 1, 0}, 0);
    play.Run(0.5f);
    int steps = 0;
    for (int i = 0; i < 30; ++i) {
      play.Run(1.0f / 60);
      steps += play.all.Get(one).onGround ? 1 : 0;
    }
    return steps > 15;
  };
  CHECK(stands(0) && stands(50) && !stands(65));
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

  // A large one reaches him while he holds it. It must not push him back (CCreature::CommonStunSetup), but it does before he strikes.
  Play large(Floor(60));
  settings.radius = 0.9f;
  settings.health = 20;
  const std::size_t big = large.all.Add(settings, {0, 0.9f, -1}, 0);
  large.prey.position = play.prey.position;
  large.Run(0.05f);
  CHECK(large.Count(Kind::Pushed) > 0);
  blow.number = 1;
  large.all.Strike(blow);
  large.Run(0.05f);
  CHECK(large.all.Get(big).Mode() == Mode::Stunned);
  const auto pushes = large.Count(Kind::Pushed);
  large.Run(0.2f);
  large.prey.isStabbing = true;
  for (blow.number = 2; blow.number < 6; ++blow.number) {
    large.all.Strike(blow);
    large.Run(0.15f);
    CHECK(large.all.Get(big).Mode() == Mode::StunnedByFury);
  }
  CHECK(large.Count(Kind::Pushed) == pushes);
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
  // One that is too far above/below Vexx (HasReachablePlayer: > 20 m height) does not step, but is moved.
  play.prey.position = {0, 50, 500};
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

// A Flymbee begins its attack, and then Vexx is in its way. `change` happens between the two. How often it hurts him
template <typename Change>
static std::ptrdiff_t Sting(Change change) {
  const auto settings = CreatureSettings::Read(Actor("Creature: Flymbee", {Value("smtype", 384), Value("ctpd", 1), Value("ctst", 1), Value("ctap", 1), Value("capt", 30), Value("cpt", 10), Value("led", 40), Value("pad", 10), Value("cit", 0.1), Value("catt", 30),
      Value("cflt", 0.5), Value("fspeed", 4), Value("tspeed", 360), Value("capd", 3), Value("vva", 360)}, {ModeOf("idle", false), ModeOf("approach", true), ModeOf("attack", false)}), nullptr, 1);
  CHECK(settings.has_value());
  Play play(Floor(60));
  play.all.Add(*settings, {0, 2, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -8};
  const Creature& one = play.all.Get(0);
  for (int i = 0; i < 2400 && one.Mode() != CreatureMode::Attack; ++i)
    play.Run(1.0f / 60);
  CHECK(one.Mode() == CreatureMode::Attack && play.Count(Kind::Hurt) == 0);
  change(play);
  play.prey.position = one.position + Vector{0.5f, -0.2f, 0};
  play.Run(0.1f);
  return play.Count(Kind::Hurt);
}

// CCreature::AdvanceApproachMode has no clock, and AdvanceReturnMode ends where the creature may walk again.
static void TestApproachAndWayHome() {
  auto settings = Podling();
  settings.approach = {0.5f, 0}; // the time of the mode is only whether it has the mode
  Play play(Floor(200));
  const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
  const Creature& body = play.all.Get(one);
  play.prey.position = body.position + Vector{0, 0.12f, 0} + Vector{-std::sin(body.yaw), 0, -std::cos(body.yaw)} * 8;
  for (int i = 0; i < 600 && body.Mode() != Mode::Approach; ++i)
    play.Run(1.0f / 60);
  CHECK(body.Mode() == Mode::Approach);
  const Vector ahead = Vector{-std::sin(body.yaw), 0, -std::cos(body.yaw)} * 10;
  for (int i = 0; i < 8 * 60; ++i) { // he runs away, always ten meters before it
    play.prey.position = Vector{body.position[0], Vexx::kSole, body.position[2]} + ahead;
    play.Run(1.0f / 60);
  }
  CHECK(body.Mode() == Mode::Approach && !play.Had(Mode::Return));
  CHECK(std::hypot(body.position[0], body.position[2]) > 15);

  // He is gone. It walks back, but not all the way: inside its range it patrols again.
  play.prey.isThere = false;
  play.events.clear();
  for (int i = 0; i < 3600 && !(play.Had(Mode::Return) && body.Mode() == Mode::Patrol); ++i)
    play.Run(1.0f / 60);
  CHECK(play.Had(Mode::Return) && body.Mode() == Mode::Patrol);
  const float away = std::hypot(body.position[0], body.position[2]);
  CHECK(away > 5 && away < 8.5f);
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

  // A Flymbee that only flies about pushes him and does not hurt: CCreature::BounceAndDamagePlayerOnCollision is true in its attack alone.
  auto settings = CreatureSettings::Read(Actor("Creature: Flymbee", {Value("smtype", 384), Value("ctpd", 1), Value("ctst", 1), Value("cit", 1)}, {ModeOf("idle", false)}), nullptr, 1);
  CHECK(settings && settings->flies);
  Play other(Floor(60));
  other.all.Add(*settings, {0, 0.7f, 0}, 0);
  other.prey.position = {0.6f, Vexx::kSole, 0};
  other.Run(0.5f);
  CHECK(other.Count(Kind::Hurt) == 0 && other.all.Get(0).Mode() == CreatureMode::Idle);

  // In its attack it hurts, but not somebody who was just hurt.
  CHECK(Sting([](Play& play) { play.prey.canBeHurt = false; }) == 0);
  // CRecentPlayerAttacks::FindAttack: while one of his blows of this mode covers the creature, its touch does nothing to him. A blow
  // that is somewhere else does not protect him.
  CHECK(Sting([](Play& play) { play.prey.blows = {{play.all.Get(0).position + Vector{2, 0, 0}, play.all.Get(0).position, 0.5f}}; }) == 0);
  CHECK(Sting([](Play& play) { play.prey.blows = {{play.all.Get(0).position + Vector{9, 0, 0}, play.all.Get(0).position + Vector{5, 0, 0}, 0.5f}}; }) == 1);
  CHECK(Sting([](Play&) {}) == 1);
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

// The forward speed of a Podling counts only if it finds ways: the night ones have one, but only run as their animation does.
static void TestPodlingSpeed() {
  const auto farthest = [](bool usesWays) {
    CreatureSettings settings = Podling();
    settings.moveSpeed = {7, 0};
    settings.usesWays = usesWays;
    Play play(Floor(60));
    play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, 30};
    float most = 0, last = 0;
    Vector before = play.all.Get(0).position;
    for (int i = 0; i < 300; ++i) {
      play.Run(0.1f);
      last = Length(play.all.Get(0).position - before) / 0.1f;
      before = play.all.Get(0).position;
      most = std::max(most, last);
    }
    return most;
  };
  CHECK(farthest(false) < 3.5f); // the animation: three units a second
  CHECK(farthest(true) > 7);
}

// One that flies looks ahead, and does not touch the wall.
static void TestFlyAround() {
  CreatureSettings settings = Podling();
  settings.flies = true;
  settings.usesWays = true; // without this, a Podling is moved by its animations alone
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
  const auto hurts = [](auto change) { return Sting(change); };
  CHECK(hurts([](Play&) {}) == 1);
  CHECK(hurts([](Play& play) { play.prey.isInvincible = true; }) == 0);
  CHECK(hurts([](Play& play) { play.prey.passes = true; }) == 0);
  CHECK(hurts([](Play& play) { play.all.SetBrainDead(true); }) == 1); // its touch still hurts
  // While Vexx is no target (the setting 0x40000, off for 5 s at the start of a level and in scenes), no touch hurts him,
  // an attack that has begun ends, and nobody comes for him. CCreature::CanTarget
  CHECK(hurts([](Play& play) { play.prey.isTarget = false; }) == 0);
  for (const bool isTarget : {true, false}) {
    Play calm(Floor(60));
    const std::size_t one = calm.all.Add(Podling(), {0, 0.5f, 0}, 0);
    calm.prey.position = {0, Vexx::kSole, -3};
    calm.prey.isTarget = isTarget;
    calm.Run(3);
    CHECK(calm.Had(Mode::Alert) == isTarget && calm.Had(Mode::Approach) == isTarget && calm.Had(Mode::Attack) == isTarget && (isTarget || calm.Count(Kind::Hurt) == 0));
    if (!isTarget) { // and when he is one again, it comes
      calm.prey.isTarget = true;
      calm.Run(3);
      CHECK(calm.Had(Mode::Approach) || calm.Had(Mode::Attack));
    }
    (void)one;
  }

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

static void TestCreatureGaps() {
  // ParseProperty: lear, pahdi, cpsi, cmup, cmdp, cf bits 16 & 128, scale, crdv
  const auto parsed = CreatureSettings::Read(
      Actor("Creature: Podling",
            {Value("lear", 1), Value("pahd", 3), Value("pahdi", 2), Value("pspeed", 30), Value("cpsi", 15),
             Value("cmup", 40), Value("cmdp", 25), Value("cf", 16 | 128), Value("crd", 6), Value("crdv", 1.5)},
            {ModeOf("idle", false)}),
      nullptr, 2.5f);
  CHECK(parsed && parsed->leashedToRegion && Near(parsed->scale, 2.5f));
  CHECK(Near(parsed->patrolHeight.usual, 3) && Near(parsed->patrolHeight.added, 2));
  CHECK(Near(parsed->pitchSpeed.usual, 30) && Near(parsed->pitchSpeed.added, 15));
  CHECK(Near(parsed->maxUpPitch, 40) && Near(parsed->maxDownPitch, 25));
  CHECK(parsed->noLostDespawn && parsed->noFallDeath && Near(parsed->retreatDistanceVariation, 1.5f));

  // HasReachablePlayer: 60 m away horizontally at the same height still steps (only height > 20 pauses it)
  {
    Play play(Floor(200));
    const std::size_t one = play.all.Add(Podling(), {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, 80};
    play.Run(5);
    CHECK(play.Had(Mode::Patrol) && !play.all.Get(one).IsGone());
  }

  // HomeRegion (lear): ignores prey outside the home region
  {
    auto settings = Podling();
    settings.leashedToRegion = true;
    settings.leash = {0, 0};
    Play play(Floor(60));
    const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.all.SetHomeRegion(one, [](const Vector& p) { return std::fabs(p[0]) <= 3 && std::fabs(p[2]) <= 3; });
    play.prey.position = {0, Vexx::kSole, -10}; // outside the 3x3 region (> 5m away)
    play.Run(2);
    CHECK(!play.Had(Mode::Alert));
    play.prey.position = {0, Vexx::kSole, -2}; // inside the region
    play.Run(1);
    CHECK(play.Had(Mode::Alert));
  }

  // Limited life time
  {
    Play play(Floor(60));
    const std::size_t one = play.all.Add(Podling(), {0, 0.5f, 0}, 0);
    play.all.SetLifeTime(one, 0.5f);
    play.prey.position = {0, Vexx::kSole, 30};
    play.Run(0.3f);
    CHECK(!play.all.Get(one).IsGone());
    play.Run(0.3f);
    CHECK(play.all.Get(one).IsGone() && play.Count(Kind::Gone) == 1);
  }

  // Lost outside leash: emits Lost after 20 s unless noLostDespawn (cf & 16) is set
  for (const bool noDespawn : {false, true}) {
    auto settings = Podling();
    settings.leash = {2, 0};
    settings.noLostDespawn = noDespawn;
    Play play(Floor(100));
    const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.all.Carry(one, {0, 0, 0});
    play.prey.position = {0, Vexx::kSole, 40};
    play.prey.isThere = false;
    // Push it outside leash with velocity/home-region mismatch
    play.all.SetHomeRegion(one, [](const Vector&) { return false; });
    play.Run(21);
    CHECK(noDespawn ? play.Count(Kind::Lost) == 0 : play.Count(Kind::Lost) == 1);
  }

  // Fall death respects noFallDeath (cf & 128)
  for (const bool noFall : {false, true}) {
    auto settings = Podling();
    settings.noFallDeath = noFall;
    Play play(Floor(1));
    play.all.Add(settings, {10, 50, 10}, 0); // over the void
    play.prey.position = {10, 50, 10};
    play.prey.isThere = false;
    play.Run(3);
    CHECK(noFall ? play.Count(Kind::Died) == 0 : play.Count(Kind::Died) == 1);
  }

  // Water entry emits HitWater; immediate drowning (<= 0.2s) removes immediately
  {
    Play play(Floor(60));
    Water pool;
    pool.place = {{{20, 0, 0, 0}, {0, 20, 0, 0}, {0, 0, 20, 0}}};
    play.world.SetWater({pool});
    const std::size_t immediate = play.all.Add(Podling(), {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, 20};
    play.Run(0.1f);
    CHECK(play.Count(Kind::HitWater) == 1 && play.all.Get(immediate).IsGone());

    Play later(Floor(60));
    later.world.SetWater({pool});
    const std::size_t dry = later.all.Add(Podling(), {25, 0.5f, 0}, 0);
    later.prey.position = {25, Vexx::kSole, 20};
    later.Run(0.5f);
    CHECK(later.Count(Kind::HitWater) == 0);
    later.all.MoveTo(dry, {0, 0.5f, 0});
    later.Run(0.1f);
    CHECK(later.Count(Kind::HitWater) == 1 && later.all.Get(dry).Mode() == Mode::Die);
  }

  // CommandTo (jcmd): goes to commanded point in Return mode ignoring prey, and stops in Idle upon arrival
  {
    Play play(Floor(60));
    const std::size_t one = play.all.Add(Podling(), {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, -3}; // right in front of it, ignored while commanded
    play.all.CommandTo(one, {6, 0.5f, 0});
    CHECK(play.all.Get(one).Mode() == Mode::Return);
    for (int i = 0; i < 300 && play.all.Get(one).Mode() == Mode::Return; ++i)
      play.Run(1.0f / 60);
    CHECK(!play.Had(Mode::Alert) && play.all.Get(one).Mode() == Mode::Idle);
    CHECK(Length(Vector{play.all.Get(one).position[0] - 6, 0, play.all.Get(one).position[2]}) < 1.0f);
  }

  // Retreat respects home region/circle bounds
  {
    auto settings = Podling();
    settings.retreat = {5, 0};
    settings.retreatDistance = 12;
    settings.patrol = {4, 0};
    settings.clips[static_cast<std::size_t>(Mode::Retreat)] = settings.clips[static_cast<std::size_t>(Mode::Patrol)];
    Play play(Floor(60));
    const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.all.SetHomeRegion(one, [](const Vector& p) { return std::fabs(p[0]) <= 4 && std::fabs(p[2]) <= 4; });
    play.prey.position = {0, Vexx::kSole, -1};
    play.Run(3);
    CHECK(std::fabs(play.all.Get(one).position[0]) < 6 && std::fabs(play.all.Get(one).position[2]) < 6);
  }
}

int main() {
  TestCreatureGaps();
  TestCheats();
  TestPodlingSpeed();
  TestFlyAround();
  TestKeepApart();
  TestSenses();
  TestSettings();
  TestLife();
  TestApproachAndWayHome();
  TestForgetsWhenStunned();
  TestPushInSpace();
  TestSteepGround();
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
