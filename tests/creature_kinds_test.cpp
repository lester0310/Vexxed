// Checks what single kinds of creatures do in their own way, on a made-up floor. Needs no game files.
#include "creature_builder.hpp"
#include "creatures/flying_things.hpp"

#include <cmath>
#include <cstdio>

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)
static bool Near(float a, float b, float most = 0.02f) { return std::fabs(a - b) <= most; }

// These modes carry it `speed` units ahead in a second.
static void LetWalk(CreatureSettings& settings, std::initializer_list<Mode> modes, float speed) {
  for (const Mode mode : modes)
    for (auto& clip : settings.clips[static_cast<std::size_t>(mode)])
      clip.way = {{0, 0, 0}, {0, 0, -speed}};
}

static CreatureSettings Minion() {
  auto settings = CreatureSettings::Read(
      Actor("Creature: ShadowMinion",
            {Value("health", 4), Value("tspeed", 300), Value("hva", 180), Value("led", 40), Value("pad", 8), Value("cit", 1), Value("cpt", 10),
             Value("cadt", 10), Value("capt", 60), Value("capd", 3), Value("catt", -1), Value("ctat", -1), Value("cstt", -1), Value("cevt", 1),
             Value("cevp", 100), Value("cevd", 3), Value("cccdd", 3), Value("smstep", 0.5)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("approach", false), ModeOf("evade", false), ModeOf("swinglow", true),
             ModeOf("swinghigh", true), ModeOf("throw", true), ModeOf("idleattack", false), ModeOf("idlelook", true), ModeOf("taunt", true),
             ModeOf("stunned", true), ModeOf("die", true), ModeOf("return", false)}),
      nullptr, 1);
  LetWalk(*settings, {Mode::Approach}, 4);
  return *settings;
}

static void TestMinion() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Minion(), {0, 0.5f, 0}, 0);
  play.all.SetTool(one, 1); // a sword
  play.prey.position = {0, Vexx::kSole, -8};
  play.Run(4);
  CHECK(play.Had(Mode::Approach) && play.Had(Mode::SwingLow) && !play.Had(Mode::SwingHigh));
  CHECK(play.Had(Mode::Evade)); // after a swing it hides behind its shield
  CHECK(Length(play.all.Get(one).position - play.prey.position) < 3);

  // While it does that, nothing hurts it.
  for (int i = 0; i < 200 && play.all.Get(one).Mode() != Mode::Evade; ++i)
    play.Run(1.0f / 60);
  Blow blow;
  blow.from = blow.to = play.all.Get(one).position;
  blow.number = 1;
  play.all.Strike(blow);
  play.Run(0.1f);
  CHECK(play.all.Get(one).health == 4 && play.all.Get(one).Mode() == Mode::Evade && play.Count(Kind::Hit) == 1);
  for (int i = 0; i < 200 && !play.all.Get(one).IsStriking(); ++i)
    play.Run(1.0f / 60);
  blow.number = 2;
  play.all.Strike(blow);
  play.Run(0.1f);
  CHECK(play.all.Get(one).health == 3 && play.all.Get(one).Mode() == Mode::Stunned);

  // It waits as long as he cannot be hurt.
  play.prey.canBeHurt = false;
  play.Run(3);
  CHECK(play.all.Get(one).Mode() == Mode::IdleAttack);
  play.Run(3);
  CHECK(play.all.Get(one).Mode() == Mode::IdleAttack);

  // It sees an attack that is close, and guards itself.
  Play other(Floor(60));
  const std::size_t two = other.all.Add(Minion(), {0, 0.5f, 0}, 0);
  other.all.SetTool(two, 3); // a torch, which is short
  other.prey.position = {0, Vexx::kSole, -2.6f};
  other.prey.attack = 1;
  other.Run(0.1f);
  CHECK(other.all.Get(two).Mode() == Mode::Evade);
}

static void TestStarThrower() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Minion(), {0, 0.5f, 0}, 0);
  play.all.SetTool(one, 5);
  play.prey.position = {0, Vexx::kSole, -9};
  play.Run(2);
  CHECK(play.Had(Mode::Throw) && !play.Had(Mode::SwingLow));
  CHECK(Length(play.all.Get(one).position - play.prey.position) > 5); // it stays away
}

static CreatureSettings Flemblossom(const char* code, float turnsWithin) {
  return *CreatureSettings::Read(Actor(code,
                                       {Value("health", 1), Value("tspeed", 180), Value("hva", 360), Value("led", 20), Value("cit", 100), Value("cadt", 4), Value("capd", 12),
                                        Value("catt", -1), Value("cfb2yaw", turnsWithin)},
                                       {ModeOf("idle", false), ModeOf("attack", true), ModeOf("die", true)}),
                                 nullptr, 1);
}

static void TestFlemblossoms() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Flemblossom("Creature: Flemblossom1", 0), {0, 3, 0}, 0);
  play.prey.position = {0, 3, -14};
  play.Run(1);
  CHECK(!play.Had(Mode::Attack)); // too far
  play.prey.position = {5, 3, 8};
  play.Run(3.5f);
  CHECK(play.Had(Mode::Attack));
  CHECK(play.all.Get(one).position == Vector({0, 3, 0})); // it neither falls nor walks
  play.prey.position = {0, 9, -3};
  play.Run(2);
  CHECK(play.all.Get(one).Mode() == Mode::Idle); // too high

  // The other kind only turns a little.
  Play other(Floor(60));
  const std::size_t two = other.all.Add(Flemblossom("Creature: Flemblossom2", 45), {0, 1, 0}, 0);
  other.prey.position = {-2, 1, -8};
  other.Run(2);
  CHECK(other.all.Get(two).Mode() == Mode::Attack && Near(other.all.Get(two).yaw, std::atan2(2.0f, 8.0f)));
  other.prey.position = {-8, 1, -2};
  other.Run(2);
  CHECK(other.all.Get(two).Mode() == Mode::Idle);
}

static CreatureSettings Creep(const char* code, float approach = 0) { // the game gives a creep no time for it
  auto settings = CreatureSettings::Read(
      Actor(code,
            {Value("health", 1), Value("gravity", 1.5), Value("tspeed", 180), Value("hva", 180), Value("led", 20), Value("pad", 20), Value("cit", 10), Value("cpt", 10),
             Value("capt", approach), Value("catt", 10), Value("cipt", 1), Value("crct", -1), Value("ctpd", 1), Value("ctst", 1), Value("smstep", 0.5), Value("smjd", 5), Value("smjh", 0.35)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("approach", false), ModeOf("attack", false), ModeOf("sink", true), ModeOf("idlesink", false),
             ModeOf("hide", true), ModeOf("rise1", true), ModeOf("rise2", true), ModeOf("recover", true), ModeOf("return", false), ModeOf("die", true)}),
      nullptr, 1);
  LetWalk(*settings, {Mode::Approach}, 3);
  return *settings;
}

static void TestCreep() {
  constexpr float kBack = 0, kFace = 3.14159265f; // it stands at z = 0, and he at -7
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Creep("Creature: ShadowCreep"), {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -7};
  play.prey.yaw = kBack;
  play.Run(3);
  CHECK(play.Had(Mode::Approach) && play.Had(Mode::Attack) && play.Count(Kind::Hurt) > 0);

  // He looks at it: it hides in the ground, and nothing hits it there.
  Play other(Floor(60));
  const std::size_t two = other.all.Add(Creep("Creature: ShadowCreep"), {0, 0.5f, 0}, 0);
  other.prey.position = {0, Vexx::kSole, -4};
  other.prey.yaw = kFace;
  other.Run(5);
  CHECK(!other.Had(Mode::Attack) && other.Had(Mode::Sink) && other.all.Get(two).Mode() == Mode::Hide && other.all.Get(two).IsHidden());
  Blow blow;
  blow.from = blow.to = other.all.Get(two).position;
  blow.number = 1;
  other.all.Strike(blow);
  other.Run(0.1f);
  CHECK(other.all.Get(two).health == 1 && other.Count(Kind::Hit) == 0);
  // He turns around, farther away: it comes up again.
  other.prey.position[2] = -8;
  other.prey.yaw = kBack;
  other.Run(6);
  CHECK(other.Had(Mode::Rise2) && other.Had(Mode::Rise1) && other.Count(Kind::Hurt) > 0);
  CHECK(!other.all.Get(one).IsHidden());

  // A Wraith does not care where he looks.
  Play third(Floor(60));
  third.all.Add(Creep("Creature: ShadowWraith", 10), {0, 0.5f, 0}, 0);
  third.prey.position = {0, Vexx::kSole, -7};
  third.prey.yaw = kFace;
  third.Run(3);
  CHECK(third.Had(Mode::Attack) && !third.Had(Mode::Sink) && third.Count(Kind::Hurt) > 0);
}

static void TestFlyingThings() {
  const SolidWorld world = Floor(60, true); // with a wall at z = -4
  Prey prey;
  prey.position = {0, Vexx::kSole, 20};
  FlyingThings things;
  FlyingThing thing;
  thing.position = {0, 1, 0};
  thing.gravity = 49;
  thing.velocity = SpeedToReach({0, 0, 20}, 0.5f, 49);
  things.Add(thing);
  using Event = FlyingThings::Event::Kind;
  std::vector<FlyingThings::Event> events;
  const auto run = [&](float seconds) {
    events.clear();
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
      for (const auto& event : things.Update(1.0f / 60, world, &prey))
        events.push_back(event);
  };
  run(0.4f);
  CHECK(events.empty() && things.All().size() == 1);
  run(0.2f);
  CHECK(events.size() == 2 && events[0].kind == Event::HitVexx && events[1].kind == Event::Over && things.All().empty());

  thing.gravity = 0;
  thing.velocity = {0, 0, -10};
  thing.staysInWall = 0.1f;
  things.Add(thing);
  run(1);
  CHECK(events.size() == 2 && events[0].kind == Event::HitWall && events[1].kind == Event::Over && Near(events[1].thing.position[2], -3.9f, 0.05f));

  // It must be 4 higher in the middle of its way.
  const float up = SpeedToRise({0, 0, 10}, 4, 49);
  CHECK(Near(up * up / (2 * 49), 4));
  CHECK(DistanceToPrey(prey, prey.position + Vector{1, 0.2f, 0}) > 0.6f && DistanceToPrey(prey, prey.position) < 0);
}

int main() {
  TestMinion();
  TestStarThrower();
  TestFlemblossoms();
  TestCreep();
  TestFlyingThings();
  if (failures == 0)
    std::printf("All checks passed.\n");
  return failures == 0 ? 0 : 1;
}
