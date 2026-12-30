// Checks TikTok and Snuffle on a made-up floor. Needs no game files.
#include "creature_builder.hpp"

#include <cmath>
#include <cstdio>

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static CreatureSettings TikTok(float health) {
  return *CreatureSettings::Read(
      Actor("Creature: TikTok",
            {Value("health", health), Value("tspeed", 110), Value("cmsi", 6.5), Value("vva", 90), Value("led", 15), Value("cit", 2), Value("cpt", 10),
             Value("catt", 6), Value("cstt", -1), Value("ccbsh", 1), Value("crct", 4), Value("ctpd", 1), Value("ctst", 3), Value("cpbb", 0.5), Value("cpbu", 0.5)},
            {ModeOf("Attack", false), ModeOf("Die", true), ModeOf("Idle", false), ModeOf("Ignite", true), ModeOf("patrol", false), ModeOf("Recover", false),
             ModeOf("Return", false), ModeOf("stunned", true), ModeOf("stunnedhigh", false)}),
      nullptr, 1);
}

static CreatureSettings Snuffle() {
  return *CreatureSettings::Read(
      Actor("Creature: Snuffle",
            {Value("health", 1), Value("sbrd", 15), Value("sbcs", 100), Value("sbes", 20), Value("sbfr", 16), Value("sbdg", 45), Value("sbtm", 5), Value("ctpd", 1),
             Value("cpbb", 1), Value("vva", 45), Value("led", 20), Value("cit", 6), Value("cpt", 10), Value("catt", 4), Value("fspeed", 0.5), Value("tspeed", 60)},
            {ModeOf("Alert", false), ModeOf("Attack", false), ModeOf("Blow", false), ModeOf("Die", true), ModeOf("Idle", false), ModeOf("Patrol", false),
             ModeOf("Return", false), ModeOf("Suck", false)}),
      nullptr, 1);
}

static Blow Strike(const Vector& place, int number) {
  Blow blow;
  blow.from = blow.to = place;
  blow.number = number;
  return blow;
}

static bool RunUntil(Play& play, std::size_t one, Mode mode, float seconds) {
  for (int i = 0; i < seconds * 60 && play.all.Get(one).Mode() != mode; ++i)
    play.Run(1.0f / 60);
  return play.all.Get(one).Mode() == mode;
}

static void TestTikTokHunts() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(TikTok(3), {0, 0.5f, 0}, 0);
  play.Run(1);
  CHECK(!play.Had(Mode::Ignite)); // he is too far away
  play.prey.position = {0, Vexx::kSole, -8};
  play.Run(0.2f);
  CHECK(play.Had(Mode::Ignite) && !play.Had(Mode::Approach));
  CHECK(RunUntil(play, one, Mode::Attack, 3));
  const float before = play.all.Get(one).position[2];
  play.Run(0.5f);
  CHECK(before - play.all.Get(one).position[2] > 2.5f); // 6.5 units a second
  CHECK(RunUntil(play, one, Mode::Recover, 3));
  CHECK(play.Count(Kind::Hurt) == 1);
  const auto hurt = std::find_if(play.events.begin(), play.events.end(), [](const auto& event) { return event.kind == Kind::Hurt; });
  CHECK(hurt != play.events.end() && hurt->isThrown && hurt->push[1] == 4 && hurt->push[2] < 0);
  play.Run(2);
  CHECK(play.all.Get(one).Mode() == Mode::Recover && play.Count(Kind::Hurt) == 1);
}

static void TestTikTokIsHit() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(TikTok(1), {0, 0.5f, 0}, 0);
  play.Run(0.5f);
  play.all.Strike(Strike(play.all.Get(one).position, 1)); // that only lights it
  play.Run(1.0f / 30);
  CHECK(play.all.Get(one).health == 1 && play.all.Get(one).Mode() == Mode::Ignite);

  play.prey.position = {0, Vexx::kSole, -12};
  CHECK(RunUntil(play, one, Mode::Attack, 3));
  play.all.Strike(Strike(play.all.Get(one).position, 2));
  play.Run(1.0f / 30);
  CHECK(play.all.Get(one).health == 1 && play.all.Get(one).Mode() == Mode::Attack);
  CHECK(RunUntil(play, one, Mode::Recover, 8));
  play.all.Strike(Strike(play.all.Get(one).position, 3));
  play.Run(3);
  CHECK(play.all.Get(one).health <= 0 && play.Count(Kind::Died) == 1);
}

static void TestTikTokGivesUp() { // he is out of its reach: after some seconds it rests, and then begins again
  Play play(Floor(60));
  const std::size_t one = play.all.Add(TikTok(1), {0, 0.5f, 0}, 0);
  play.prey.position = {0, 6, -8};
  CHECK(RunUntil(play, one, Mode::Attack, 3));
  play.Run(5);
  CHECK(play.all.Get(one).Mode() == Mode::Attack);
  CHECK(RunUntil(play, one, Mode::Recover, 2));
  CHECK(RunUntil(play, one, Mode::Ignite, 6));
}

static Vector Pulls(const Play& play) {
  Vector all{};
  for (const auto& event : play.events)
    if (event.kind == Kind::Pulled)
      all = all + event.push;
  return all;
}

static void TestSnuffle() {
  bool hasSucked = false, hasBlown = false;
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Snuffle(), {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -6};
  for (int round = 0; round < 12; ++round) {
    for (int i = 0; i < 120 && play.all.Get(one).Mode() != Mode::Suck && play.all.Get(one).Mode() != Mode::Blow; ++i)
      play.Run(1.0f / 60);
    const Mode mode = play.all.Get(one).Mode();
    CHECK(mode == Mode::Suck || mode == Mode::Blow);
    play.events.clear();
    play.Run(1);
    const float first = Pulls(play)[2];
    play.events.clear();
    play.Run(3);
    const float later = Pulls(play)[2] / 3;
    CHECK(std::fabs(later) > std::fabs(first) * 2); // it grows
    CHECK(mode == Mode::Suck ? later > 0 : later < 0); // he stands at -z
    CHECK(std::fabs(later) > 5 && std::fabs(later) < 9.6f);
    (mode == Mode::Suck ? hasSucked : hasBlown) = true;
    play.Run(1.05f);
  }
  CHECK(hasSucked && hasBlown);
  CHECK(Length(play.all.Get(one).position - Vector{0, play.all.Get(one).position[1], 0}) < 1.5f);

  play.prey.position = play.all.Get(one).position + Vector{0, 0, 6}; // behind it, he feels nothing
  play.events.clear();
  play.Run(0.5f);
  CHECK(play.Count(Kind::Pulled) == 0);
  play.all.Strike(Strike(play.all.Get(one).position, 1));
  play.Run(2);
  CHECK(play.Count(Kind::Died) == 1);
}

static void TestSnuffleTouches() {
  Play play(Floor(60));
  const std::size_t one = play.all.Add(Snuffle(), {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -5};
  play.Run(0.5f);
  CHECK(play.Count(Kind::Hurt) == 0);
  play.prey.position = play.all.Get(one).position + Vector{0, 0, -0.7f};
  play.Run(0.1f);
  CHECK(play.Count(Kind::Hurt) == 1 && play.all.Get(one).Mode() == Mode::Idle);
}

int main() {
  TestTikTokHunts();
  TestTikTokIsHit();
  TestTikTokGivesUp();
  TestSnuffle();
  TestSnuffleTouches();
  if (failures == 0)
    std::printf("All checks passed.\n");
  return failures == 0 ? 0 : 1;
}
