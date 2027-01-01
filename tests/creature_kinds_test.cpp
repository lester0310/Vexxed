// Checks what single kinds of creatures do in their own way, on a made-up floor. Needs no game files.
#include "creature_builder.hpp"
#include "files/level.hpp"
#include "game/hit_flash.hpp"
#include "game/lasting_blows.hpp"
#include "creatures/flying_things.hpp"

#include <cmath>
#include <cstdio>

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)
static bool Near(float a, float b, float most = 0.02f) { return std::fabs(a - b) <= most; }

static float FlatWay(const Vector& a, const Vector& b) { return std::hypot(a[0] - b[0], a[2] - b[2]); }

// These modes carry it `speed` units ahead in a second.
static void LetWalk(CreatureSettings& settings, std::initializer_list<Mode> modes, float speed) {
  for (const Mode mode : modes)
    for (auto& clip : settings.clips[static_cast<std::size_t>(mode)])
      clip.way = {{0, 0, 0}, {0, 0, -speed}};
}

static CreatureSettings Minion() {
  auto settings = CreatureSettings::Read(
      Actor("Creature: ShadowMinion",
            {Value("health", 4), Value("tspeed", 300), Value("vva", 180), Value("led", 40), Value("pad", 8), Value("cit", 1), Value("cpt", 10),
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
                                       {Value("health", 1), Value("tspeed", 180), Value("vva", 360), Value("led", 20), Value("cit", 100), Value("cadt", 4), Value("capd", 12),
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
            {Value("health", 1), Value("gravity", 1.5), Value("tspeed", 180), Value("vva", 180), Value("led", 20), Value("pad", 20), Value("cit", 10), Value("cpt", 10),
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
  float highest = 0, lowest = 0;
  for (int i = 0; i < 180; ++i) {
    third.Run(1 / 60.0f);
    const Creature& wraith = third.all.Get(0);
    highest = std::max(highest, wraith.pitch);
    lowest = std::min(lowest, wraith.pitch);
    CHECK(wraith.Mode() == Mode::Attack || wraith.pitch == 0);
  }
  CHECK(third.Had(Mode::Attack) && !third.Had(Mode::Sink) && third.Count(Kind::Hurt) > 0);
  CHECK(highest == 0 && lowest < -0.3f && lowest > -0.7f); // it bends down along its leap, a radian a second at most

  // A creep that has hit him does not turn to him until it has hidden.
  Play fourth(Floor(60));
  const std::size_t four = fourth.all.Add(Creep("Creature: ShadowCreep"), {0, 0.5f, 0}, 0);
  fourth.prey.position = {0, Vexx::kSole, -7};
  for (int i = 0; i < 300 && !(fourth.Had(Mode::Attack) && fourth.all.Get(four).Mode() == Mode::Idle); ++i) {
    fourth.prey.canBeHurt = fourth.Count(Kind::Hurt) == 0;
    fourth.Run(1 / 60.0f);
  }
  const float yaw = fourth.all.Get(four).yaw;
  fourth.prey.position = fourth.all.Get(four).position + Vector{5, 0, 0};
  fourth.Run(0.2f);
  CHECK(fourth.Count(Kind::Hurt) > 0 && fourth.all.Get(four).yaw == yaw);

  // Nobody jumps on the head of a Shadow Wraith or a Shadow Creep: CBaseShadowWraith replaces HandleCollisionWithPlayer, and so
  // leaves out PlayerBounceOffOfHeadEffect.
  for (const char* const name : {"Creature: ShadowWraith", "Creature: ShadowCreep"}) {
    Play above(Floor(60));
    const std::size_t wraith = above.all.Add(Creep(name), {0, 0.5f, 0}, 0);
    above.Run(0.05f);
    above.prey.position = above.all.Get(wraith).position + Vector{0, 1, 0}; // on its head
    above.Run(0.1f);
    CHECK(above.Count(Kind::Touched) > 0 && above.Count(Kind::Bounced) == 0);
  }
}

static CreatureSettings Brute(const char* code, Parts numbers, Parts modes = {}) {
  for (const auto& [name, value] : std::initializer_list<std::pair<const char*, double>>{
           {"health", 3}, {"tspeed", 180}, {"vva", 180}, {"led", 40}, {"pad", 10}, {"cit", 2}, {"cpt", 10}, {"capt", 30}, {"cadt", 10}, {"ctpd", 1}, {"ctst", 1}, {"smstep", 0.5}, {"cccdd", 2}})
    numbers.push_back(Value(name, value));
  for (const char* const name : {"idle", "patrol", "approach", "return"})
    modes.push_back(ModeOf(name, false));
  for (const char* const name : {"attack", "alert", "stunned", "die"})
    modes.push_back(ModeOf(name, true));
  auto settings = CreatureSettings::Read(Actor(code, std::move(numbers), std::move(modes)), nullptr, 1);
  LetWalk(*settings, {Mode::Approach, Mode::Return}, 4);
  return *settings;
}

static void TestKrunk() {
  auto settings = Brute("Creature: Krunk", {Value("calt", -1), Value("catt", 4), Value("capd", 2), Value("cipt", 2), Value("cstt", 0.5), Value("crct", -1)}, {ModeOf("recover", true)});
  LetWalk(settings, {Mode::Attack}, 8);
  Play play(Floor(60));
  const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -8};
  play.Run(3.5f);
  CHECK(play.Had(Mode::Alert) && play.Had(Mode::Attack) && play.Had(Mode::Recover) && play.Count(Kind::Hurt) == 1);

  // It misses him: it runs on, and skids.
  Play other(Floor(60));
  other.all.Add(settings, {0, 0.5f, 0}, 0);
  other.prey.position = {0, Vexx::kSole, -8};
  for (int i = 0; i < 600 && !other.Had(Mode::Attack); ++i)
    other.Run(1.0f / 60);
  other.prey.position = {4, Vexx::kSole, -8};
  other.Run(2);
  CHECK(other.Had(Mode::Recover) && other.Count(Kind::Hurt) == 0 && other.all.Get(one).position[2] < -10);

  // It does not even start while he cannot be hurt.
  Play third(Floor(60));
  third.all.Add(settings, {0, 0.5f, 0}, 0);
  third.prey.position = {0, Vexx::kSole, -8};
  third.prey.canBeHurt = false;
  third.Run(5);
  CHECK(!third.Had(Mode::Alert));
}

static void TestModdax() {
  auto settings = Brute("Creature: Moddax", {Value("calt", -1), Value("catt", -1), Value("capd", 2), Value("cstt", 0.5)});
  settings.parts.push_back({2, {}, 0.4f}); // its jaw
  Play play(Floor(60));
  const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -6};
  play.Run(5);
  CHECK(play.Had(Mode::Attack) && play.Count(Kind::Hurt) == 0); // it stands too far away to touch him with its body
  play.all.SetParts(one, {{0, 0, -1.5f}});
  play.Run(3);
  CHECK(play.Count(Kind::Hurt) > 0);

  // It bites where it looked: it does not turn after him during the attack (CModdax::MovesTowardsTargetDuringAttack is 0).
  Play other(Floor(60));
  const std::size_t two = other.all.Add(settings, {0, 0.5f, 0}, 0);
  other.prey.position = {0, Vexx::kSole, -6};
  for (int i = 0; i < 600 && other.all.Get(two).Mode() != Mode::Attack; ++i)
    other.Run(1.0f / 60);
  CHECK(other.all.Get(two).Mode() == Mode::Attack);
  const float before = other.all.Get(two).yaw;
  other.prey.position = other.all.Get(two).position + Vector{6, 0, 0}; // he steps to its side
  other.Run(3.0f / 60);
  CHECK(other.all.Get(two).Mode() == Mode::Attack && std::fabs(other.all.Get(two).yaw - before) < 0.001f);
}

static void TestGooBeast() {
  auto settings = Brute("Creature: GooBeast", {Value("calt", -1), Value("catt", 30), Value("capd", 8), Value("cipt", 2.5)});
  LetWalk(settings, {Mode::Attack}, 4);
  settings.clips[static_cast<std::size_t>(Mode::Attack)][0].repeats = true;
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -10};
  play.Run(6);
  // One touch does not end its hunt: it has no taunt, so it comes again (CCreature::EnterModeAfterCollisionWithPlayer).
  CHECK(play.Had(Mode::Attack) && !play.Had(Mode::Patrol) && !play.Had(Mode::Retreat) && play.Count(Kind::Hurt) > 1);
}

// A Puggle that has hurt him by a touch in its attack stays in its attack (EnterModeAfterCollisionWithPlayer leads there again,
// and CCreature::EnterAttackOrNextBestMode does nothing to one that attacks). It does not rest and walk away.
static void TestPuggleAfterTouch() {
  auto settings = Brute("Creature: Puggle", {Value("calt", 0.2), Value("catt", 30), Value("capd", 8), Value("cipt", 2.5)}, {ModeOf("patrol", false)});
  LetWalk(settings, {Mode::Attack}, 4);
  settings.clips[static_cast<std::size_t>(Mode::Attack)][0].repeats = true;
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -10};
  for (int i = 0; i < 600 && play.Count(Kind::Hurt) == 0; ++i)
    play.Run(1.0f / 60);
  CHECK(play.Count(Kind::Hurt) == 1 && play.all.Get(0).Mode() == Mode::Attack);
  play.Run(1);
  CHECK(play.all.Get(0).Mode() == Mode::Attack && !play.Had(Mode::Patrol) && !play.Had(Mode::Retreat));
}

static void TestFlightPath() {
  auto settings = Brute("Creature: Flymbee", {Value("calt", -1), Value("catt", 30), Value("capd", 3), Value("cflt", 30), Value("cflp", 100), Value("fspeed", 1)},
                        {ModeOf("flank", true)});
  CHECK(settings.approaching.size() == 3 && settings.circlesFor == 1);
  settings.flies = true;
  for (auto& path : settings.approaching) { // up for a second, and down again
    path.length = 2;
    path.way = {{0, 0, 0}, {0, 1.5f, 0}, {0, 0, 0}};
  }
  Play play(Floor(60));
  const std::size_t one = play.all.Add(settings, {0, 3, 0}, 0);
  play.prey.position = {0, 3, -9};
  float lowest = 100, highest = -100;
  for (int i = 0; i < 240; ++i) {
    play.Run(1.0f / 60);
    if (play.all.Get(one).Mode() != Mode::Approach)
      continue;
    lowest = std::min(lowest, play.all.Get(one).position[1]);
    highest = std::max(highest, play.all.Get(one).position[1]);
  }
  CHECK(play.Had(Mode::Approach) && highest - lowest > 1 && highest - lowest < 3);
}

static void TestSmallGoo() {
  using Brood = Creatures::Brood;
  auto big = Brute("Creature: GooBeast", {Value("calt", -1), Value("catt", 30), Value("capd", 8)}), small = Brute("Creature: MiniGooBeast", {Value("mgbrt", 7)});
  big.health = small.health = 1;
  Play play(Floor(60));
  play.prey.position = {0, Vexx::kSole, -20};
  int blows = 0;
  const auto kill = [&](std::size_t one) {
    Blow blow;
    blow.kind = AttackKind::Slash1;
    blow.damage = 1;
    blow.number = ++blows;
    blow.from = blow.to = play.all.Get(one).position;
    const int before = play.Count(Kind::Splits);
    play.all.Strike(blow);
    play.Run(0.1f);
    return play.Count(Kind::Splits) - before;
  };
  const std::size_t first = play.all.Add(big, {0, 0.5f, 0}, 0);
  CHECK(kill(first) == 2);
  CHECK(play.all.TakeUnborn(first) == Brood::First && play.all.TakeUnborn(first) == Brood::Extra && play.all.TakeUnborn(first) == Brood::None);

  // It grows after 7 seconds.
  const std::size_t child = play.all.Add(small, {8, 0.5f, 0}, 0);
  play.all.Raise(child, Brood::Extra);
  play.Run(6.5f);
  CHECK(play.Count(Kind::Grows) == 0 && !play.all.Get(child).IsGone());
  play.Run(1);
  CHECK(play.Count(Kind::Grows) == 1 && play.all.Get(child).IsGone() && play.all.BroodOf(child) == Brood::Extra);

  // There are never more than five extra ones: the first death made one of them, and then only one comes out.
  for (int i = 1; i <= 6; ++i) {
    const std::size_t one = play.all.Add(big, {-8, 0.5f, 0}, 0);
    play.all.Raise(one, Brood::Extra);
    CHECK(kill(one) == (i <= 4 ? 2 : 1));
    CHECK(play.all.TakeUnborn(one) == Brood::Extra);
  }

  // Vexx kills a small one by touching it. Then there is room for another.
  const std::size_t weak = play.all.Add(small, {0, 0.5f, 10}, 0);
  play.all.Raise(weak, Brood::Extra);
  play.Run(0.2f);
  play.prey.position = play.all.Get(weak).position;
  play.Run(0.3f);
  CHECK(play.all.Get(weak).Mode() == Mode::Die && play.Count(Kind::Hurt) == 0);
  play.prey.position = {0, Vexx::kSole, -20};
  CHECK(kill(play.all.Add(big, {8, 0.5f, 8}, 0)) == 2);
}

static void TestGuard() {
  auto settings = Brute("Creature: YabuGuard", {Value("catt", -1), Value("capd", 3.25), Value("cevt", 1.25), Value("cevp", 100), Value("cevd", 3), Value("cstt", -1), Value("crct", -1),
                                               Value("csp", 100), Value("gxwt", 0.5), Value("hstime", 2)},
                        {ModeOf("swingaxe", true), ModeOf("pullaxe", true), ModeOf("evade", false), ModeOf("recover", true)});
  Play play(Floor(60));
  const std::size_t one = play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -6};
  play.Run(3.5f);
  CHECK(play.Had(Mode::SwingAxe) && play.Had(Mode::PullAxe) && !play.Had(Mode::Attack));
  play.prey.attack = 1;
  for (int i = 0; i < 600 && play.all.Get(one).Mode() != Mode::Evade; ++i)
    play.Run(1.0f / 60);
  Blow blow;
  blow.from = blow.to = play.all.Get(one).position;
  const auto strike = [&](int number) {
    blow.number = number;
    play.all.Strike(blow);
    play.Run(0.1f);
  };
  strike(1);
  CHECK(play.all.Get(one).health == 3); // it guards itself
  for (int i = 0; i < 600 && play.all.Get(one).Mode() != Mode::SwingAxe; ++i)
    play.Run(1.0f / 60);
  strike(2);
  CHECK(play.all.Get(one).health == 2 && play.all.Get(one).Mode() == Mode::Stunned);
  strike(3);
  CHECK(play.all.Get(one).health == 1); // `hstime` 2 gives no safety: CCreature::Setup sets that time to 0 for every creature
  play.Run(0.5f);
  CHECK(play.all.Get(one).Mode() == Mode::Evade);
}

// The links change how much is seen of a ghost; here the test does it.
static void RunGhost(Play& play, float seconds, float& shown) {
  for (int i = 0; i < std::lround(seconds * 60); ++i) {
    float change = 0;
    for (const auto& event : play.events)
      if (event.kind == Kind::Says)
        change = event.name == "Appear" ? 0.5f : -0.5f;
    if (play.all.Get(0).IsHidden())
      change = shown = 0;
    play.all.SetOpacity(0, shown = std::clamp(shown + change / 60, 0.0f, 1.0f));
    play.Run(1.0f / 60);
  }
}

static void TestGhosts() {
  for (const char* const code : {"Creature: Whisper", "Creature: Snicker"}) {
    const auto settings = Brute(code, {Value("calt", -1), Value("catt", 5), Value("cpt", 1), Value("capd", 7), Value("cipt", 4), Value("fspeed", 4), Value("health", 1)},
                                {ModeOf("fadeaway", false), ModeOf("swoopattack", true)});
    Play play(Floor(60));
    play.all.Add(settings, {20, 1, 0}, 0);
    play.prey.position = {0, Vexx::kSole, 0};
    play.prey.view = {1, 0, 0};
    float shown = 0;
    RunGhost(play, 0.5f, shown);
    CHECK(play.all.Get(0).IsHidden());
    Blow blow;
    blow.from = blow.to = play.all.Get(0).position;
    blow.number = 1;
    play.all.Strike(blow);
    CHECK(play.all.Get(0).health == 1); // nobody can hit what is not there

    for (int i = 0; i < 300 && !play.Had(Mode::Alert); ++i)
      RunGhost(play, 1.0f / 60, shown);
    const Creature& ghost = play.all.Get(0);
    CHECK(!ghost.IsHidden() && std::fabs(ghost.position[0] - 7) < 0.2f && std::fabs(ghost.position[2]) < 0.2f); // where the camera looks
    RunGhost(play, 6, shown);
    CHECK(play.Count(Kind::Hurt) == 1 && play.Had(Mode::FadeAway) && play.Count(Kind::Pushed) == 0);
    CHECK(ghost.IsHidden() && ghost.Mode() == Mode::Patrol);
  }
}

// A walker turns to Vexx before it goes; a Goo Beast goes at once where it looks.
static void TestTurnsFirst() {
  for (const bool isBeast : {false, true}) {
    const auto settings = Brute(isBeast ? "Creature: GooBeast" : "Creature: ShadowMinion", {Value("catt", 30), Value("fspeed", 4), Value("health", 1), Value("tspeed", 90)}, {ModeOf("approach", true)});
    Play play(Floor(60));
    play.all.Add(settings, {0, 1, 0}, 0); // it looks along -z
    play.prey.position = {0, Vexx::kSole, -20};
    const Creature& one = play.all.Get(0);
    for (int i = 0; i < 300 && one.Mode() != Mode::Approach; ++i)
      play.Run(1.0f / 60);
    play.prey.position[2] = 20; // now he is behind it
    float least = 1, way = 0;
    int stands = 0;
    for (int i = 0; i < 180; ++i) {
      const Vector old = one.position;
      const float yaw = one.yaw;
      play.Run(1.0f / 60);
      const float x = one.position[0] - old[0], z = one.position[2] - old[2], moved = std::hypot(x, z);
      way += moved;
      stands += moved < 0.001f;
      if (moved > 0.01f)
        least = std::min(least, std::max(-(x * std::sin(one.yaw) + z * std::cos(one.yaw)), -(x * std::sin(yaw) + z * std::cos(yaw))) / moved);
    }
    CHECK(one.Mode() == Mode::Approach && way > 6 && least > (isBeast ? 0.99f : 0.78f) && (isBeast ? stands == 0 : stands > 20));
  }
}

// It leans while it turns after him, 5 degrees a second at most, and is upright again when it has vanished.
static void TestLean() {
  const auto settings = Brute("Creature: Snicker", {Value("calt", -1), Value("catt", 5), Value("cpt", 1), Value("capd", 7), Value("cipt", 4), Value("fspeed", 4), Value("health", 1), Value("tspeed", 20)},
                              {ModeOf("fadeaway", false), ModeOf("swoopattack", true)});
  Play play(Floor(60));
  play.all.Add(settings, {20, 1, 0}, 0);
  play.prey.position = {0, Vexx::kSole, 0};
  play.prey.view = {1, 0, 0};
  float shown = 0, most = 0;
  int leaning = 0;
  const Creature& ghost = play.all.Get(0);
  for (int i = 0; i < 900 && !(play.Had(Mode::FadeAway) && ghost.IsHidden()); ++i) {
    const bool comes = ghost.Mode() == Mode::SwoopAttack || ghost.Mode() == Mode::Attack;
    if (comes && play.Count(Kind::Hurt) == 0)
      play.prey.position[2] += 4.0f / 60;
    leaning += comes;
    RunGhost(play, 1.0f / 60, shown);
    most = std::max(most, -ghost.lean);
  }
  const float degrees = most * 180 / 3.14159265f;
  CHECK(degrees > 1 && degrees <= 5 * static_cast<float>(leaning + 2) / 60 && degrees <= 45);
  CHECK(ghost.IsHidden() && std::fabs(ghost.lean) < 0.01f);
}

static void TestHobbleTrod() {
  auto settings = Brute("Creature: HobbleTrod", {Value("health", 1), Value("cipt", 3), Value("ccbu", 4.5), Value("ccbb", 5)}, {ModeOf("evade", false), ModeOf("stunnedfar", true)});
  LetWalk(settings, {Mode::Evade}, 2);
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -8};
  const Creature& one = play.all.Get(0);
  play.Run(3);
  CHECK(play.Had(Mode::Approach) && one.IsHolding() && play.all.IsAnyHolding() && play.Count(Kind::Says) == 1);
  const auto distance = [&] { return Length(play.prey.position - one.position); };
  CHECK(distance() > 2.8f && distance() < 4.5f);
  play.prey.position = one.position + Vector{0, 0, -2}; // he comes near, so it goes back
  play.Run(2);
  CHECK(play.Had(Mode::Evade) && distance() > 3 && one.IsHolding());

  play.prey.breaksFree = true;
  play.Run(0.1f);
  CHECK(!one.IsHolding() && one.Mode() == Mode::StunnedFar);
  play.prey.breaksFree = false;
  play.Run(1.5f);
  play.prey.position = one.position + Vector{0, 0, -3};
  play.Run(1);
  CHECK(!one.IsHolding()); // it is tired
  play.Run(4);
  CHECK(one.IsHolding());
  play.prey.position = one.position + Vector{0, 0, -12};
  play.Run(0.1f);
  CHECK(!one.IsHolding());

  play.Run(4);
  CHECK(one.IsHolding());
  Blow blow;
  blow.kind = AttackKind::Slash1;
  blow.from = blow.to = one.position;
  blow.number = 1;
  play.all.Strike(blow);
  play.Run(0.5f);
  CHECK(!one.IsHolding() && !play.all.IsAnyHolding()); // dead
}

static void TestFlopper() {
  auto settings = Brute("Creature: Flopper", {Value("health", 1), Value("catt", 30), Value("capd", 5), Value("cipt", 0.5), Value("smjh", 1.3), Value("smjd", 3), Value("gravity", 3.5), Value("cpbu", 1.25)},
                        {ModeOf("dive", true), ModeOf("bump", true), ModeOf("lookaround", true), ModeOf("jump", true), ModeOf("holdposition", false), ModeOf("stunnedhigh", true)});
  LetWalk(settings, {Mode::Attack}, 4.5f);
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -8};
  const Creature& one = play.all.Get(0);
  for (int i = 0; i < 300 && one.Mode() != Mode::Dive; ++i) {
    CHECK(one.IsHidden());
    play.Run(1.0f / 60);
  }
  CHECK(one.Mode() == Mode::Dive && !one.IsHidden() && std::fabs(Length(play.prey.position - one.position) - 3) < 0.2f);
  play.Run(0.1f);
  CHECK(one.pitch > 0);
  play.Run(0.5f);
  CHECK(one.pitch < 0);
  for (int i = 0; i < 60 && play.Count(Kind::Hurt) == 0; ++i)
    play.Run(1.0f / 60);
  CHECK(one.Mode() == Mode::Dive && play.Count(Kind::Hurt) == 1);
  play.prey.canBeHurt = false;
  play.Run(1);
  CHECK(one.Mode() == Mode::HoldPosition && one.IsHidden() && play.Count(Kind::Says) == 1);
  play.prey.canBeHurt = true; // now it comes up under him
  play.Run(1.5f);
  CHECK(play.Had(Mode::Bump) && play.Count(Kind::Hurt) == 2);
}

static void TestBlastBugs() {
  const auto settings = Brute("Creature: BlastBug", {Value("catt", 3), Value("capt", 2), Value("capd", 0.25), Value("cipt", 2.5), Value("cstt", 1), Value("cpbu", 1), Value("cpbb", 1)}, {ModeOf("flank", true)});
  Play play(Floor(60));
  play.all.Add(settings, {-3, 0.5f, 0}, 0);
  play.all.Add(settings, {3, 0.5f, 0}, 0);
  play.all.Add(settings, {30, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -20};
  play.prey.isThere = false;
  play.Run(0.1f);
  CHECK(play.all.PartnerOf(0) == 1 && play.all.PartnerOf(1) == Creatures::kNone && play.all.Get(1).isPaired && !play.all.Get(2).isPaired);
  CHECK(play.Count(Kind::Says) == 1);

  play.prey.isThere = true;
  play.prey.position = (play.all.Get(0).position + play.all.Get(1).position) * 0.5f; // between them
  play.Run(0.2f);
  CHECK(play.Count(Kind::Shocks) == 1 && play.Count(Kind::Hurt) == 0 && play.all.Get(0).Mode() == Mode::Attack);
  play.Run(1.5f);
  CHECK(play.Count(Kind::Hurt) == 1);

  // Its front has a shell.
  Play other(Floor(60));
  other.all.Add(settings, {0, 0.5f, 0}, 0);
  other.prey.position = {0, Vexx::kSole, -2.5f};
  other.prey.canBeHurt = false;
  Blow blow;
  const auto strike = [&](int number) {
    blow.number = number;
    blow.from = blow.to = other.all.Get(0).position;
    other.all.Strike(blow);
    other.Run(1.0f / 60);
  };
  blow.back = 4;
  other.prey.yaw = 3.14159265f; // he looks at it
  strike(1);
  CHECK(other.all.Get(0).health == 3);
  // The blow does nothing to it, but it is stunned and pushed all the same (CCreature::HandleBeingHurt, which the BlastBug keeps).
  CHECK(other.all.Get(0).Mode() == Mode::Stunned && other.all.Get(0).position[2] > 0.01f);
  other.prey.position = other.all.Get(0).position + Vector{0, 0, 2.5f};
  strike(2);
  CHECK(other.all.Get(0).health == 2);
}

static void TestSliph() {
  const auto settings = Brute("Creature: Sliph", {Value("bhdtm", 2), Value("rhdtm", 1), Value("catt", -1), Value("cipt", 4), Value("cpbu", 1.2), Value("cpbb", 1.2)},
                              {ModeOf("hide", false), ModeOf("peek", true), ModeOf("exit", true), ModeOf("enter", true), ModeOf("throw", true), ModeOf("attack1", true),
                               ModeOf("attack2", true), ModeOf("attack5", true)});
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  const Creature& one = play.all.Get(0);
  play.prey.position = {0, Vexx::kSole, 25}; // too far away
  play.Run(0.5f);
  CHECK(one.Mode() == Mode::Hide && one.IsHidden());
  play.Run(8);
  CHECK(play.Had(Mode::Peek) && play.Had(Mode::GoIn) && !play.Had(Mode::ComeOut)); // it looks for him

  play.prey.position = {0, Vexx::kSole, -5};
  play.events.clear();
  play.Run(10);
  CHECK(play.Had(Mode::ComeOut) && play.Had(Mode::Attack5) && !play.Had(Mode::Attack1)); // as far as he is
  CHECK(play.Count(Kind::Seizes) == 0 && play.Count(Kind::Hurt) == 0); // the ball of its body does not reach him
  CHECK(Length(one.position - Vector{0, one.position[1], 0}) < 0.01f);

  play.prey.position = {0, Vexx::kSole, -1.8f};
  play.events.clear();
  for (int i = 0; i < 600 && !one.IsSeizing(); ++i)
    play.Run(1.0f / 60);
  CHECK(one.IsSeizing() && play.Count(Kind::Seizes) == 1 && play.Count(Kind::Hurt) == 0);
  play.Run(0.7f);
  CHECK(!one.IsSeizing() && play.Count(Kind::Hurt) == 1);
  for (const auto& event : play.events)
    if (event.kind == Kind::Hurt) // high into the air, and away from its hole
      CHECK(event.isThrown && std::fabs(event.push[1] - 9.6f) < 0.01f && std::fabs(event.push[2] + 6) < 0.01f);
  play.Run(1.4f);
  CHECK(play.Had(Mode::GoIn) && one.Mode() == Mode::Hide);
}

// Whoever touches Vexx while he is made of stone dies, although he cannot be hurt.
static void TestStone() {
  const auto settings = Brute("Creature: Podling", {Value("health", 3)}, {ModeOf("die", false)});
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -0.6f};
  play.prey.canBeHurt = false;
  play.Run(0.2f);
  CHECK(play.all.Get(0).health == 3);
  play.prey.position = play.all.Get(0).position + Vector{0, 0, -0.6f};
  play.prey.isStone = true;
  play.Run(0.2f);
  CHECK(play.all.Get(0).health == 0 && play.Count(Kind::Died) == 1);
}

static void TestShark() {
  auto settings = Brute("Creature: Shark", {Value("pahd", 4), Value("pspeed", 45), Value("fspeed", 3), Value("cmsi", 7), Value("crct", 3), Value("catt", 80), Value("cipt", 4), Value("creic", -1)}, {ModeOf("recover", false)});
  CHECK(settings.swims && settings.flies);
  Play play(Floor(60));
  Water lake; // from the ground to 10 above it
  lake.place = {{{100, 0, 0, 0}, {0, 20, 0, 0}, {0, 0, 100, 0}}};
  play.world.SetWater({lake});
  play.all.Add(settings, {0, 5, 0}, 0);
  const Creature& one = play.all.Get(0);
  play.prey.position = {0, 7, -14}; // on the shore
  float highest = 0, lowest = 100;
  for (int i = 0; i < 1800; ++i) {
    play.Run(1.0f / 60);
    highest = std::max(highest, one.position[1]);
    lowest = std::min(lowest, one.position[1]);
  }
  CHECK(!play.Had(Mode::Attack) && play.Count(Kind::Hurt) == 0 && highest < 10 && highest > lowest + 1);
  play.prey.isInWater = true;
  for (int i = 0; i < 1200 && play.Count(Kind::Hurt) == 0; ++i)
    play.Run(1.0f / 60);
  CHECK(play.Had(Mode::Attack) && play.Count(Kind::Hurt) == 1 && one.Mode() == Mode::Recover);
  play.Run(2.5f);
  CHECK(one.Mode() == Mode::Recover && Length(one.position - play.prey.position) > 5);
  play.Run(1);
  CHECK(one.Mode() == Mode::Patrol);
  Blow blow;
  for (int i = 0; i < 3; ++i) {
    blow.number = i + 1;
    blow.from = blow.to = one.position;
    play.all.Strike(blow);
    play.Run(0.1f);
  }
  CHECK(one.IsGone() && play.Count(Kind::Died) == 1);
}

static void TestBoulderDasher(double damage, int hurts) {
  auto settings = Brute("Creature: BoulderDasher", {Value("capt", 1000), Value("capd", 5), Value("catt", 100), Value("cipt", 4), Value("cstt", 4), Value("crct", -1), Value("smjh", 3), Value("gravity", 3.5), Value("ctpd", damage)},
                        {ModeOf("preparetojump", true), ModeOf("hitground", true), ModeOf("uncurl", true), ModeOf("recover", true)});
  Play play(Floor(60));
  play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -8};
  const Creature& one = play.all.Get(0);
  Blow blow;
  const auto strike = [&](int number, AttackKind kind) {
    blow.number = number;
    blow.kind = kind;
    blow.from = blow.to = one.position;
    play.all.Strike(blow);
    play.Run(1.0f / 60);
  };
  float highest = 0;
  for (int i = 0; i < 600 && one.Mode() != Mode::HitGround; ++i) {
    play.Run(1.0f / 60);
    highest = std::max(highest, one.position[1]);
  }
  CHECK(play.Had(Mode::ReadyToJump) && highest > 3 && highest < 4);
  CHECK(Length(one.position - play.prey.position) < 0.5f); // it falls on him
  CHECK(play.Count(Kind::Hurt) == hurts && one.Mode() == Mode::HitGround); // and hurts him with its body, not only with the shock
  strike(1, AttackKind::Pound);
  CHECK(one.health == 3); // not yet
  play.prey.position = {0, Vexx::kSole, -14};
  play.Run(1.5f);
  CHECK(play.Had(Mode::Uncurl) && one.Mode() == Mode::Stunned);
  const auto pushes = play.Count(Kind::Pushed); // it is still in his way, unlike others that are stunned
  play.prey.position = {one.position[0] + 0.5f, Vexx::kSole, one.position[2]};
  play.Run(1.0f / 60);
  CHECK(one.Mode() == Mode::Stunned && play.Count(Kind::Pushed) > pushes);
  play.prey.position = {0, Vexx::kSole, -14};
  strike(2, AttackKind::Slash1);
  CHECK(one.health == 3 && one.Mode() == Mode::Stunned);
  strike(3, AttackKind::Pound);
  CHECK(one.health == 2 && one.Mode() == Mode::Stunned);
  // A blow does not stun it anew (CBoulderDasher::HandleBeingHurt is empty): it gets up after its time, however often he pounds.
  blow.damage = 0.1f;
  for (int i = 0; i < 5; ++i) {
    strike(10 + i, AttackKind::Pound);
    play.Run(1);
  }
  CHECK(play.Had(Mode::Recover) && one.health > 1.4f && one.health < 1.9f);
  play.Run(2);
  CHECK(one.Mode() == Mode::Patrol); // and leaves him alone for a while
  const float health = one.health;
  strike(4, AttackKind::Slash1);
  CHECK(one.health == health && one.Mode() == Mode::Approach);
}

// Four points in a square, and one that is only next to the last
static WayPoints Square() {
  const auto point = [](int id, double x, double z) {
    return Group("navnode", {Value("id", id), Value("tolerance", 2), {"pos", "", {x, 0, z}, {}}});
  };
  const auto link = [](int from, int to) { return Group("navlink", {Value("startnode", from), Value("endnode", to)}); };
  return WayPoints::Read(Group("navdata", {Group("navnodes", {point(0, 0, 0), point(1, 20, 0), point(2, 20, -20), point(3, 0, -20), point(4, 0, -40)}),
                                           Group("navlinks", {link(0, 1), link(1, 2), link(2, 3), link(3, 4), link(4, 9)})}));
}

// A creature with the setting 64 goes around the corner of the square instead of straight to Vexx.
static void TestWalkOnWays() {
  const WayPoints ways = Square();
  const auto widest = [&](bool usesWays) {
    CreatureSettings settings = Brute("Creature: Moddax", {Value("cadt", 60), Value("capt", 60), Value("tspeed", 720)}, {ModeOf("approach", false), ModeOf("attack", true)});
    settings.usesWays = usesWays;
    for (auto& clip : settings.clips[static_cast<std::size_t>(Mode::Approach)])
      clip.way = {{0, 0, 0}, {0, 0, -4}};
    Play play(Floor(60));
    play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.all.SetWays(&ways);
    play.prey.position = {1, Vexx::kSole, -19};
    float most = 0;
    for (int i = 0; i < 200; ++i) {
      play.Run(0.1f);
      most = std::max(most, std::fabs(play.all.Get(0).position[0]));
    }
    CHECK(play.Had(Mode::Approach) && Length(play.all.Get(0).position - play.prey.position) < 6);
    return most;
  };
  CHECK(widest(false) < 3);
  CHECK(widest(true) > 17);
}

static void TestWayPoints() {
  const WayPoints ways = Square();
  CHECK(ways.Nearest({18, 50, -3}) == 1 && ways.IsAt({19, 9, 1}, 1) && !ways.IsAt({17, 0, 0}, 1));
  CHECK(ways.FindWay(0, 4) == (std::vector<std::size_t>{1, 2, 3, 4}) && ways.FindWay(2, 2).empty());
  CHECK(ways[3].next.size() == 2 && WayPoints().Nearest({}) == WayPoints::kNone);
  // 3D nearest picks the node closest in height too (CNavData::GetClosestNode).
  const auto stacked = WayPoints::Read(Group("navdata", {Group("navnodes", {
      Group("navnode", {Value("id", 0), Value("tolerance", 1), {"pos", "", {0, 0, 0}, {}}}),
      Group("navnode", {Value("id", 1), Value("tolerance", 1), {"pos", "", {2, 20, 0}, {}}}),
  })}));
  CHECK(stacked.Nearest({0, 19, 0}) == 1 && stacked.Nearest({0, 1, 0}) == 0);
}

static void TestRex() {
  auto settings = *CreatureSettings::Read(
      Actor("Creature: Rex", {Value("health", 1), Value("tspeed", 360), Value("cmsi", 10), Value("cstt", -1)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("run", false), ModeOf("bark", true), ModeOf("growl", true), ModeOf("jump", true),
             ModeOf("attack", true), ModeOf("stunned", true)}),
      nullptr, 1);
  LetWalk(settings, {Mode::Patrol}, 6);
  settings.parts = {{0, {}, 1}, {0, {}, 0}};
  const WayPoints ways = Square();
  Play play(Floor(60));
  const std::size_t rex = play.all.Add(settings, {0, 0.5f, 0}, 0);
  play.all.SetWays(&ways);
  play.all.SetParts(rex, {{0, 0, -3}, {0, 0, -3}});
  const auto hear = [&](const char* message) { play.all.Hear(rex, message, &play.prey); };
  const auto is = [&](Mode mode) { return play.all.Get(rex).Mode() == mode; };

  play.prey.position = {0, 8, -40};
  play.Run(3);
  CHECK(is(Mode::Idle) && Near(play.all.Get(rex).position[2], 0)); // he sleeps

  hear("start_patrol");
  play.Run(5);
  CHECK(is(Mode::Patrol) && play.all.Get(rex).position[0] > 15); // there is only one way

  hear("Approach: Entered"); // Vexx is above the last point
  play.Run(15);
  CHECK(ways.IsAt(play.all.Get(rex).position, 4) && play.Had(Mode::Bark) && !play.Had(Mode::Jump));
  hear("Approach: Exited");
  hear("Jump: Entered");
  play.Run(5);
  CHECK(play.Had(Mode::Jump) && play.Count(Kind::Hurt) == 0);
  hear("Jump: Exited");

  play.prey.position = {0, Vexx::kSole, 0};
  hear("Floor");
  for (int i = 0; i < 1200 && play.Count(Kind::Hurt) == 0; ++i)
    play.Run(1.0f / 60);
  CHECK(play.Had(Mode::Growl) && play.Had(Mode::Run) && is(Mode::Attack));
  const auto hurt = std::find_if(play.events.begin(), play.events.end(), [](const auto& event) { return event.kind == Kind::Hurt; });
  CHECK(hurt != play.events.end() && hurt->amount > 100);
  const auto count = play.Count(Kind::Hurt);
  play.prey.isThere = false;
  play.Run(2);
  CHECK(is(Mode::Idle) && play.Count(Kind::Hurt) == count);

  // Nothing hurts him. A blow on the head only stops him for a moment.
  Blow blow;
  blow.from = blow.to = play.all.Get(rex).position + Vector{-std::sin(play.all.Get(rex).yaw), 0, -std::cos(play.all.Get(rex).yaw)} * 3;
  blow.number = 1;
  blow.damage = 50;
  play.all.Strike(blow);
  play.Run(0.1f);
  CHECK(is(Mode::Stunned) && play.all.Get(rex).health == 1);
  play.prey.isThere = true;
  play.Run(1.1f);
  CHECK(!is(Mode::Stunned));

  hear("Floor"); // Vexx has left it: he forgets him
  play.prey.position = {0, 30, 0};
  play.Run(3);
  CHECK(is(Mode::Patrol));

  // Who falls on him stuns him, but only who comes from above: once Vexx stands in his room it is too late (CRex::GuardRoom).
  for (const bool stoodFirst : {false, true}) {
    Play room(Floor(60));
    const std::size_t dog = room.all.Add(settings, {0, 0.5f, 0}, 0);
    room.all.SetWays(&ways);
    room.all.Hear(dog, "start_patrol", &room.prey);
    room.prey.position = {0, 8, -40};
    room.prey.canBeHurt = false;
    room.Run(1);
    room.all.Hear(dog, "Floor", &room.prey);
    room.prey.isOnGround = stoodFirst;
    for (int i = 0; i < 600 && room.all.Get(dog).Mode() != Mode::Run; ++i) // he growls first
      room.Run(1.0f / 60);
    room.Run(0.1f);
    CHECK(room.all.Get(dog).Mode() == Mode::Run);
    room.prey.isOnGround = false;
    room.prey.canBounce = true; // he falls on him
    room.prey.position = room.all.Get(dog).position + Vector{0, 0.3f, 0};
    room.Run(0.1f);
    CHECK((room.all.Get(dog).Mode() == Mode::Stunned) == !stoodFirst);
  }
}

static CreatureSettings Sumo() {
  return *CreatureSettings::Read(
      Actor("Bosses: Sumo2",
            {Value("ims", 4), Value("sak1", 3.8), Value("sak2", 3.5), Value("sak3", 4), Value("its", 40), Value("tsak1", 60), Value("tsak2", 75),
             Value("tsak3", 120), Value("idas", 40), Value("dasafk", 25), Value("dasask", 25), Value("dasatk", 28), Value("btfl", 2),
             Value("btfs", 60), Value("dapbbm", 2.5), Value("oasnbm", 2), Value("cpbb", 1.5), Value("cpbu", 0.5), Value("cnb_s1", 1), Value("cstt", 2),
             Value("pad", 7), Value("smstep", 2)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("approach", false), ModeOf("attack", false), ModeOf("taunt", true),
             ModeOf("preattack", true), ModeOf("stunned", false), ModeOf("bellybounce", true), ModeOf("comeon", true), ModeOf("flinch", true),
             ModeOf("presummon", true), ModeOf("summonrock", true), ModeOf("throwrock", true), ModeOf("return", false), ModeOf("laugh", true),
             ModeOf("edgegrab", true), ModeOf("knockout3", true)}),
      nullptr, 1);
}

static void TestSumo() {
  constexpr float kRadius = 20;
  Play play(Floor(kRadius + 2)); // as in his level, the stone reaches a little further than the ring
  const std::size_t one = play.all.Add(Sumo(), {0, 0.5f, 0}, 0);
  const auto& sumo = play.all.Get(one);
  play.all.SetRing(one, {{0, 0, 0}, kRadius});
  const auto until = [&](Mode mode, float most) {
    for (int i = 0; i < static_cast<int>(most * 60) && sumo.Mode() != mode; ++i)
      play.Run(1.0f / 60);
    return sumo.Mode() == mode;
  };
  int number = 0;
  const auto strike = [&](float behind) { // stands so far behind him
    play.prey.position = sumo.position + Vector{std::sin(sumo.yaw), 0, std::cos(sumo.yaw)} * behind;
    play.prey.position[1] = Vexx::kSole;
    play.prey.yaw = behind > 0 ? sumo.yaw : sumo.yaw + 3.14159f;
    Blow blow;
    blow.back = 3;
    blow.from = blow.to = sumo.position;
    blow.number = ++number;
    play.all.Strike(blow);
    play.Run(1.0f / 60);
  };

  play.prey.position = {0, Vexx::kSole, -15};
  play.Run(3);
  CHECK(sumo.Mode() == Mode::Idle); // the level must begin the round
  for (int round = 0; round < 4; ++round) {
    play.events.clear();
    play.prey.position = {0, Vexx::kSole, -15};
    play.all.Hear(one, "RoundStarted", &play.prey);
    play.Run(0.1f);
    CHECK(sumo.Mode() == Mode::Taunt);
    CHECK(until(Mode::Approach, 2));
    if (round == 0) { // from the front, he answers with his belly
      play.prey.position = sumo.position + Vector{-std::sin(sumo.yaw), 0, -std::cos(sumo.yaw)} * 2.5f;
      play.Run(0.1f);
      CHECK(sumo.Mode() == Mode::BellyBounce);
      play.prey.position = {0, Vexx::kSole, -15};
      CHECK(until(Mode::Approach, 2));
      strike(1.2f); // from behind it pushes him, but nothing else
      CHECK(sumo.Mode() == Mode::Flinch && sumo.health == 1 && Length(sumo.velocity) > 5);
    }
    play.prey.position = {0, Vexx::kSole, -15};
    CHECK(until(Mode::Attack, 12));
    play.prey.position = {-15, Vexx::kSole, 0}; // he runs past him, and out of the ring
    CHECK(until(Mode::Stunned, 2));
    CHECK(Length(sumo.position) > kRadius && sumo.position[1] > -0.1f);
    if (round == 1) { // too late: he comes back, and is as strong as before
      CHECK(until(Mode::Taunt, 2.1f) && until(Mode::Approach, 2));
      CHECK(until(Mode::Attack, 12));
      play.prey.position = {15, Vexx::kSole, 0};
      CHECK(until(Mode::Stunned, 3));
    }
    play.Run(1);
    strike(-1.2f); // from the front nothing happens
    CHECK(sumo.Mode() == Mode::Stunned);
    strike(1.2f);
    CHECK(sumo.Mode() == (round < 3 ? Mode::EdgeGrab : Mode::Knockout));
    play.Run(5);
    CHECK(play.Count(Kind::LostRound) == (round < 3 ? 1 : 0) && play.Count(Kind::Ended) == (round < 3 ? 0 : 1));
    CHECK(play.Count(Kind::Died) == 0);
    if (round < 3) { // the level puts him back
      play.all.MoveTo(one, {0, 0.5f, 0});
      play.all.Hear(one, Creature::kResetMessage, &play.prey);
      play.Run(0.1f);
      CHECK(sumo.Mode() == Mode::Idle);
    }
  }

  // After a while he throws rocks, and he laughs when Vexx dies.
  Play other(Floor(kRadius));
  auto settings = Sumo();
  settings.summonEvery = 1;
  other.all.SetRing(other.all.Add(std::move(settings), {0, 0.5f, 0}, 0), {{0, 0, 0}, kRadius});
  other.prey.position = {0, Vexx::kSole, -15};
  other.all.Hear(0, "RoundStarted", &other.prey);
  other.Run(20);
  const auto thrown = std::count_if(other.events.begin(), other.events.end(), [](const auto& event) { return event.kind == Kind::ModeChange && event.to == Mode::ThrowRock; });
  CHECK(other.Had(Mode::Presummon) && thrown >= 3);
  other.prey.isThere = false;
  other.Run(0.1f);
  CHECK(other.all.Get(0).Mode() == Mode::Laugh);

  // While Vexx is not on the ring he walks around, also when only a little of it is left. He never stays at the edge for ever.
  Play small(Floor(5));
  const std::size_t last = small.all.Add(Sumo(), {0, 0.5f, 0}, 0);
  const auto& walker = small.all.Get(last);
  small.all.SetRing(last, {{0, 0, 0}, 4.6f});
  small.prey.position = {0, Vexx::kSole, 4};
  small.all.Hear(last, "RoundStarted", &small.prey);
  small.Run(1);
  small.prey.position = {0, Vexx::kSole, 30};
  small.Run(3);
  for (int i = 0; i < 10; ++i) {
    const Vector before = walker.position;
    float way = 0;
    for (int k = 0; k < 60; ++k) {
      small.Run(0.1f);
      way = std::max(way, FlatWay(walker.position, before));
    }
    CHECK(walker.Mode() == Mode::Patrol && way > 0.5f && std::hypot(walker.position[0], walker.position[2]) < 4.6f);
  }
}

// The first one pulls Vexx to himself, strikes him and throws him out of the ring.
static void TestMummy() {
  auto settings = *CreatureSettings::Read(
      Actor("Bosses: Mummy", {Value("health", 3), Value("tspeed", 180), Value("crct", 2), Value("cstt", -1), Value("cit", 2.5), Value("smstep", 0.75)},
            {ModeOf("idle", false), ModeOf("taunt", true), ModeOf("rollup", true), ModeOf("unroll", true), ModeOf("recover", false), ModeOf("stunned", true),
             ModeOf("slamattackjump", true), ModeOf("slamattackland", true), ModeOf("die", true)}),
      nullptr, 1);
  settings.ReadBall(TextPart{"actor", "", {}, {{"actor_variables", "", {}, {Value("is", 5.5), Value("sah1", 7), Value("sah2", 8), Value("ibat", 8), Value("batfh", 12), Value("ctpd", 1)}}}}, 1);
  CHECK(settings.rolls.moves == (std::array<float, 3>{5.5f, 7, 8}) && settings.rolls.times == (std::array<float, 3>{8, 12, 8}));
  struct Fight {
    Play play{Floor(12)};
    std::size_t one;
    int blows = 0;
    explicit Fight(const CreatureSettings& settings) : one(play.all.Add(settings, {0, 1, 0}, 0)) {
      play.all.SetRing(one, {{0, 0, 0}, 11});
      play.prey.position = {0, Vexx::kSole, -8};
    }
    const Creature& Mummy() { return play.all.Get(one); }
    bool Until(Mode mode, float most) {
      for (int i = 0; i < static_cast<int>(most * 60) && Mummy().Mode() != mode; ++i) {
        if (Mummy().Mode() == Mode::RollUp && Mummy().ModeTime() > 0.2f && !Mummy().Ball())
          play.all.Hear(one, "StartFadeIn", &play.prey); // as its animation says
        play.Run(1.0f / 60);
      }
      return Mummy().Mode() == mode;
    }
    void Strike() {
      Blow blow;
      blow.from = blow.to = Mummy().Middle();
      blow.number = ++blows;
      play.all.Strike(blow);
      play.Run(1.0f / 60);
    }
  };

  // It waits until he is in the arena. As a ball it hits him once, and then it does not need to rest.
  {
    Fight fight(settings);
    fight.play.Run(5);
    CHECK(fight.Mummy().Mode() == Mode::Idle);
    fight.play.all.Hear(fight.one, "Entered", &fight.play.prey, false); // somebody else: CBaseMummy::HandleHey listens only for Vexx
    fight.play.Run(5);
    CHECK(fight.Mummy().Mode() == Mode::Idle && !fight.play.Had(Mode::RollUp));
    fight.play.all.Hear(fight.one, "Entered", &fight.play.prey);
    CHECK(fight.Until(Mode::RollUp, 5) && !fight.Mummy().Ball());
    CHECK(fight.Until(Mode::Attack, 3) && fight.Mummy().Ball() && fight.Mummy().IsHidden());
    fight.Strike();
    CHECK(fight.Mummy().health == 3);
    CHECK(fight.Until(Mode::Unroll, 5) && fight.play.Count(Kind::Hurt) == 1 && !fight.Mummy().IsHidden());
    CHECK(fight.Until(Mode::Taunt, 3) && !fight.play.Had(Mode::Recover));
  }

  // He keeps away from it: at the edge it bounces after him, and stays in the arena.
  Fight fight(settings);
  fight.play.all.Hear(fight.one, "Entered", &fight.play.prey);
  CHECK(fight.Until(Mode::Attack, 9));
  float farthest = 0;
  bool hasCursor = false;
  for (int i = 0; i < 60 * 20 && fight.Mummy().Ball(); ++i) {
    const Vector ball = fight.Mummy().position;
    fight.play.prey.position = ball[2] < 0 ? Vector{0, Vexx::kSole, 9} : Vector{0, Vexx::kSole, -9};
    if (Length(ball - fight.play.prey.position) < 5)
      fight.play.prey.position = {9, Vexx::kSole, 0};
    fight.play.Run(1.0f / 60);
    farthest = std::max(farthest, std::hypot(ball[0], ball[2]));
    hasCursor = hasCursor || fight.Mummy().Cursor();
  }
  CHECK(farthest < 14 && fight.play.Count(Kind::Hurt) == 0);
  CHECK(!hasCursor || fight.play.Had(Mode::BallBounce));

  // Then it rests, and each second blow hurts it. Afterwards it falls on him.
  fight.play.prey.position = {4, Vexx::kSole, 0};
  CHECK(fight.Until(Mode::Recover, 5));
  fight.Strike();
  CHECK(fight.Mummy().health == 3 && fight.Mummy().Mode() == Mode::Stunned);
  fight.Strike();
  CHECK(fight.Mummy().health == 2);
  CHECK(fight.Until(Mode::SlamAttackJump, 3));
  fight.Strike();
  CHECK(fight.Mummy().health == 2);
  CHECK(fight.Until(Mode::SlamAttackLand, 3) && Length(fight.Mummy().position - Vector{4, fight.Mummy().position[1], 0}) < 0.1f);
  CHECK(fight.Until(Mode::Taunt, 3));
}

static void TestFirstSumo() {
  const auto settings = *CreatureSettings::Read(
      Actor("Bosses: Sumo1",
            {Value("ims", 1), Value("sak1", 2), Value("sak2", 3), Value("its", 30), Value("tsak1", 60), Value("tsak2", 90), Value("idas", 25),
             Value("dasafk", 25), Value("dasask", 25), Value("btfl", 60), Value("btfs", 1), Value("msat", 3), Value("bht", 2.5), Value("sf", -0.225),
             Value("cpbb", 1.5), Value("cpbu", 0.5), Value("dapbbm", 2), Value("cstt", 2), Value("cnb_s1", 1), Value("smstep", 2)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("approach", false), ModeOf("attack", false), ModeOf("taunt", true),
             ModeOf("preattack", true), ModeOf("stunned", false), ModeOf("bellybounce", true), ModeOf("comeon", true), ModeOf("flinch", true),
             ModeOf("presummon", true), ModeOf("summonplayer", false), ModeOf("pickup", true), ModeOf("punch", false), ModeOf("toss", true),
             ModeOf("return", false), ModeOf("laugh", true), ModeOf("knockout", true), ModeOf("knockout2", true), ModeOf("knockout3", true)}),
      nullptr, 1);
  struct Fight {
    Play play{Floor(22)};
    std::size_t one;
    explicit Fight(const CreatureSettings& settings) : one(play.all.Add(settings, {0, 0.5f, 0}, 0)) {
      play.all.SetRing(one, {{0, 0, 0}, 20});
      play.prey.position = {0, Vexx::kSole, -12};
    }
    const Creature& Sumo() { return play.all.Get(one); }
    void Hear(std::string_view message) { play.all.Hear(one, message, &play.prey); }
    bool Until(Mode mode, float most) { // Vexx goes where he is pulled
      for (int i = 0; i < static_cast<int>(most * 60) && Sumo().Mode() != mode; ++i) {
        const std::size_t before = play.events.size();
        play.Run(1.0f / 60);
        for (std::size_t k = before; k < play.events.size(); ++k)
          if (play.events[k].kind == Kind::Pulled)
            play.prey.position = play.prey.position + play.events[k].push;
      }
      return Sumo().Mode() == mode;
    }
    long Says(std::string_view name) {
      return std::count_if(play.events.begin(), play.events.end(), [&](const auto& event) { return event.name == name; });
    }
  };

  { // CSumo1::HandleHey: every "RoundStarted" gives the player the control back, and every "SumoScore" in a fight takes it.
    Fight fight(settings);
    fight.Hear("RoundStarted");
    fight.play.Run(0.1f);
    fight.Hear("RoundStarted");
    fight.play.Run(0.1f);
    CHECK(fight.Says("RestoreUserControl") == 2);
    fight.Hear("SumoScore");
    fight.play.Run(0.1f);
    CHECK(fight.Says("RemoveUserControl") == 1 && fight.Sumo().Mode() == Mode::Laugh);
    fight.Hear("SumoScore");
    fight.play.Run(0.1f);
    CHECK(fight.Says("RemoveUserControl") == 2 && fight.Says("player_knockout1") + fight.Says("player_knockout2") <= 1);
  }

  { // CSumo1::ExitSummonPlayerMode: the wait for the next pull begins when he takes Vexx. So he does not pull again right after Vexx broke free.
    CreatureSettings slow = settings;
    slow.summonEvery = 8;
    slow.summonVaries = 0;
    Fight fight(slow);
    fight.Hear("RoundStarted");
    CHECK(fight.Until(Mode::SummonPrey, 20) && fight.Sumo().NextPullIn() < 0);
    CHECK(fight.Until(Mode::PickUp, 6) && fight.Sumo().NextPullIn() > 7.9f);
    CHECK(fight.Until(Mode::Punch, 2));
    fight.play.prey.breaksFree = true;
    fight.play.Run(1.0f / 60);
    CHECK(fight.Sumo().Mode() == Mode::Taunt && fight.Sumo().NextPullIn() > 5);
  }

  for (const bool breaksFree : {false, true}) {
    Fight fight(settings);
    const auto& sumo = fight.Sumo();
    fight.Hear("RoundStarted");
    CHECK(fight.Until(Mode::SummonPrey, 10) && fight.Says("RestoreUserControl") == 1 && sumo.GuardsPrey());
    fight.play.Run(1);
    CHECK(!sumo.StopsButtons() && fight.play.Count(Kind::Pulled) == 0); // he warns first
    fight.play.Run(0.7f);
    CHECK(sumo.Mode() == Mode::SummonPrey && fight.play.Count(Kind::Pulled) > 0 && sumo.StopsButtons() && !sumo.StopsPrey()); // Vexx may still run away
    CHECK(fight.Until(Mode::PickUp, 4) && sumo.HasInHands() && sumo.StopsPrey());
    CHECK(fight.Until(Mode::Punch, 2) && !sumo.HasPunched());
    fight.Hear("PunchedPlayer");
    fight.play.Run(0.1f);
    CHECK(sumo.HasPunched() && sumo.ShowsPunch());
    if (breaksFree) {
      fight.play.prey.breaksFree = true;
      fight.play.Run(1.0f / 60);
      fight.play.prey.breaksFree = false;
      CHECK(sumo.Mode() == Mode::Taunt && !sumo.HasInHands() && !sumo.StopsPrey() && fight.Says("PlayerBrokeFree") == 1);
      continue;
    }
    CHECK(fight.Until(Mode::Toss, 2.6f) && sumo.HasInHands());
    fight.Hear("ReleasePlayer");
    fight.play.Run(1.0f / 60);
    const auto& tossed = std::find_if(fight.play.events.begin(), fight.play.events.end(), [](const auto& event) { return event.kind == Kind::Tossed; });
    CHECK(tossed != fight.play.events.end() && tossed->push[1] == 15 && !sumo.HasInHands() && !sumo.StopsPrey());
    CHECK(tossed != fight.play.events.end() && Dot(tossed->push, {std::sin(sumo.yaw), 0, std::cos(sumo.yaw)}) > 0); // behind him

    for (int round = 0; round < 3; ++round) { // Vexx is out of the ring, three times
      // He can fall below the update range before the score is processed
      // or while Sumo laughs. The level moves him back only after the laugh.
      const auto inRing = fight.play.prey.position;
      fight.Hear("SumoScore");
      if (round == 1)
        fight.play.prey.position[1] -= 44;
      fight.play.Run(1.0f / 60);
      CHECK(sumo.Mode() == Mode::Laugh && fight.Says(round == 0 ? "player_knockout1" : round == 1 ? "player_knockout2" : "player_knockout3") == 1);
      if (round == 0)
        fight.play.prey.position[1] -= 44;
      CHECK(fight.Until(Mode::Idle, 3));
      CHECK(fight.play.Count(Kind::WonRound) == round + 1);
      fight.play.prey.position = inRing;
      fight.Hear(Creature::kResetMessage);
      fight.Hear("RoundStarted");
      fight.play.Run(0.1f);
      if (round < 2)
        CHECK(fight.Says("RestoreUserControl") == round + 2);
    }
    CHECK(fight.play.Count(Kind::WonRound) == 3);
    CHECK(std::count_if(fight.play.events.begin(), fight.play.events.end(), [](const auto& event) { return event.kind == Kind::WonRound && event.amount == 1; }) == 1);
    fight.play.prey.isThere = false;
    fight.play.Run(0.1f);
    CHECK(fight.play.Count(Kind::Restarts) == 1);
  }

  auto dashes = settings;
  dashes.dashEvery = 1;
  dashes.summonEvery = 60;
  // Timberdale's sumo.atr has no ctpd. The dash still throws Vexx back at twice the normal speed.
  {
    Fight tackle(dashes);
    tackle.Hear("RoundStarted");
    CHECK(tackle.Until(Mode::Attack, 20));
    for (int i = 0; i < 60 && !tackle.play.Count(Kind::Hurt); ++i)
      tackle.play.Run(1.0f / 60);
    const auto hit = std::find_if(tackle.play.events.begin(), tackle.play.events.end(), [](const auto& event) { return event.kind == Kind::Hurt; });
    CHECK(hit != tackle.play.events.end());
    if (hit != tackle.play.events.end()) {
      CHECK(hit->isThrown && hit->amount == 0);
      Vexx vexx;
      VexxSettings player;
      const float health = vexx.health;
      vexx.Hurt(player, tackle.Sumo().position, hit->amount, hit->push);
      CHECK(vexx.action == Vexx::Action::KnockedBack && vexx.health == health);
      CHECK(Near(vexx.HorizontalSpeed(), 15) && Near(vexx.velocity[1], 4));
      VexxFlash flash;
      CHECK(!flash.Update(1.0f / 60, vexx.UnhurtableFor(), player.unhurtableTime));
      vexx.Hurt(player, tackle.Sumo().position, 1, hit->push);
      CHECK(vexx.health == health - 1 && flash.Update(1.0f / 60, vexx.UnhurtableFor(), player.unhurtableTime));
    }
    // Overlap on subsequent frames of the same tackle must not restart the knockback.
    tackle.play.Run(0.1f);
    CHECK(tackle.play.Count(Kind::Hurt) == 1);
  }

  // He loses three rounds.
  Fight fight(dashes);
  const auto& sumo = fight.Sumo();
  const Mode falls[] = {Mode::FirstKnockout, Mode::SecondKnockout, Mode::Knockout};
  for (int round = 0; round < 3; ++round) {
    fight.play.prey.position = {0, Vexx::kSole, -12};
    fight.Hear("RoundStarted");
    CHECK(fight.Until(Mode::Attack, 20));
    fight.play.prey.position = {-12, Vexx::kSole, 0};
    CHECK(fight.Until(Mode::Stunned, 3));
    fight.play.Run(0.5f);
    fight.play.prey.position = sumo.position + Vector{std::sin(sumo.yaw), 0, std::cos(sumo.yaw)} * 1.2f;
    fight.play.prey.position[1] = Vexx::kSole;
    fight.play.prey.yaw = sumo.yaw;
    Blow blow;
    blow.back = 3;
    blow.from = blow.to = sumo.position;
    blow.number = round + 1;
    fight.play.all.Strike(blow);
    fight.play.Run(1.0f / 60);
    CHECK(sumo.Mode() == falls[round] && !sumo.GuardsPrey());
    fight.play.Run(3);
    CHECK(fight.play.Count(Kind::LostRound) == round + 1);
    if (round < 2) {
      CHECK(fight.Says(round == 0 ? "EndRound1" : "EndRound2") == 1);
      fight.play.all.MoveTo(fight.one, {0, 0.5f, 0});
      fight.Hear(Creature::kResetMessage);
      fight.play.Run(0.1f);
      CHECK(sumo.Mode() == Mode::Idle);
    }
  }
  CHECK(fight.play.Count(Kind::Ended) == 1 && fight.Says("sumo_knockout1") == 1 && fight.Says("sumo_knockout3") == 1);
}

static CreatureSettings Yabu() {
  return *CreatureSettings::Read(
      Actor("Bosses: NormalYabu1", {Value("health", 1), Value("tspeed", 360), Value("ctat", 1.75)},
            {ModeOf("idle", false), ModeOf("idle2", false), ModeOf("battleintro", true), ModeOf("disappear", true), ModeOf("reappear", true),
             ModeOf("inhibitplayer", false), ModeOf("point", true), ModeOf("scream", true), ModeOf("summonwraiths", true), ModeOf("summonwraiths2", true),
             ModeOf("summonwraithstoself", false), ModeOf("summonwraithstoself2", true), ModeOf("taunt", true), ModeOf("throwsmall", true), ModeOf("victory", true)}),
      nullptr, 1);
}

static CreatureSettings Wraith(const char* code) {
  return *CreatureSettings::Read(
      Actor(code, {Value("health", 3), Value("tspeed", 180), Value("fspeed", 5), Value("pad", 18), Value("led", 50), Value("cipt", 4), Value("cipv", 2),
                   Value("smjd", 5), Value("smjh", 0.35), Value("gravity", 1.5), Value("smstep", 0.5), Value("ctpd", 1), Value("ctst", 1), Value("vva", 180)},
            {ModeOf("idle", false), ModeOf("patrol", false), ModeOf("approach", false), ModeOf("attack", false), ModeOf("flank", false), ModeOf("die", true)}),
      nullptr, 1);
}

// Yabu and those that he makes; the test does what the links of his animations and the level do.
struct YabuFight {
  Play play{Floor(17)};
  int blows = 0;
  std::size_t yabu, seen = 0;

  YabuFight() : yabu(play.all.Add(Yabu(), {15, 0.5f, 0}, 1.5708f)) {
    play.all.SetRing(yabu, {{0, 0, 0}, 16.8f});
    play.all.SetPoints(yabu, {{{17, 0, 0}, {6, 0, 14}, {-6, 0, 14}, {-17, 0, 0}, {-6, 0, -14}, {6, 0, -14}}});
    play.prey.position = {-6, Vexx::kSole, 0};
  }
  const Creature& Boss() const { return play.all.Get(yabu); }
  bool Is(Mode mode) const { return Boss().Mode() == mode; }
  std::size_t Living() const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < play.all.Count(); ++i)
      count += play.all.Get(i).IsServant() && !play.all.Get(i).IsHarmless() ? 1 : 0;
    return count;
  }
  void Say(const char* message) { play.all.Hear(yabu, message, &play.prey); }
  void Run(float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
      play.Run(1.0f / 60);
      for (; seen < play.events.size(); ++seen) {
        const auto event = play.events[seen];
        if (event.kind == Kind::Summons)
          play.all.Serve(play.all.Add(Wraith(event.name == Creature::kWraithFile ? "Bosses: YabuShadowWraith" : "Bosses: YabuShadowWraith2"), event.push, event.amount), yabu);
        if (event.kind != Kind::ModeChange || event.creature != yabu)
          continue;
        if (event.to == Mode::SummonWraiths) {
          Say("SummonWraiths1");
          Say("SummonWraiths2");
        } else if (event.to == Mode::SummonWraiths2) {
          Say("SummonShadowLegion");
        } else if (event.to == Mode::Point) {
          Say("GetVexx");
        }
      }
    }
  }
  bool Until(Mode mode, float most) {
    for (int i = 0; i < static_cast<int>(most * 60) && !Is(mode); ++i)
      Run(1.0f / 60 + 0.001f);
    return Is(mode);
  }
  void BeatAll() {
    for (std::size_t i = 0; i < play.all.Count(); ++i) {
      if (!play.all.Get(i).IsServant() || play.all.Get(i).IsHarmless())
        continue;
      Blow blow;
      blow.damage = 3;
      blow.radius = 0.1f;
      blow.from = blow.to = play.all.Get(i).Middle();
      blow.number = ++blows;
      play.all.Strike(blow);
    }
    Run(0.1f);
  }
};

static void TestYabu() {
  YabuFight fight;
  auto& play = fight.play;
  CHECK(Near(fight.Boss().position[0], 17)); // at the first point
  fight.Run(5);
  CHECK(fight.Is(Mode::Idle) && fight.Living() == 0);
  fight.Say("mode: battleintro");
  fight.Run(1.2f);
  CHECK(fight.Is(Mode::BattleIntro) && play.Count(Kind::Ended) >= 1);

  fight.Say("mode: summonwraiths");
  fight.Run(0.5f);
  CHECK(fight.Is(Mode::SummonWraiths) && fight.Living() == 10);
  play.prey.canBeHurt = false; // so that they leave him alone
  CHECK(fight.Until(Mode::Idle2, 5));
  fight.Run(8);
  CHECK(fight.Living() == 10 && fight.Is(Mode::Idle2)); // they stay in the citadel, and he waits
  play.prey.canBeHurt = true;
  fight.Run(8);
  CHECK(play.Count(Kind::Hurt) > 0);

  // Two times ten, then he screams, and disappears.
  fight.BeatAll();
  CHECK(fight.Is(Mode::SummonWraiths) && fight.Living() == 10);
  CHECK(fight.Until(Mode::Idle2, 5));
  fight.BeatAll();
  CHECK(fight.Living() == 0 && fight.Is(Mode::Scream));
  CHECK(fight.Until(Mode::Reappear, 6) && Near(std::hypot(fight.Boss().position[0], fight.Boss().position[2]), 16, 1.5f));
  CHECK(FlatWay(fight.Boss().position, play.prey.position) > 10);

  // Four attacks with fire, two throws each, from another place each time
  play.events.clear();
  fight.seen = 0;
  play.prey.position = {0, Vexx::kSole, 0};
  CHECK(fight.Until(Mode::SummonWraiths, 40));
  const auto changes = [&](Mode mode) {
    return std::count_if(play.events.begin(), play.events.end(), [&](const auto& event) { return event.kind == Kind::ModeChange && event.creature == fight.yabu && event.to == mode; });
  };
  CHECK(changes(Mode::ThrowSmall) == 8 && changes(Mode::Disappear) == 4);

  // Who comes too close is held, and Yabu goes away.
  CHECK(fight.Until(Mode::Idle2, 5));
  const Vector place = fight.Boss().position;
  play.prey.position = {place[0] * 0.6f, Vexx::kSole, place[2] * 0.6f};
  fight.Run(0.1f);
  CHECK(fight.Is(Mode::Inhibit) && fight.Boss().IsHolding());
  CHECK(fight.Until(Mode::Disappear, 1.5f) && fight.Until(Mode::Reappear, 3));
  CHECK(FlatWay(fight.Boss().position, place) > 5 && fight.Boss().IsHolding());
  play.prey.breaksFree = true;
  fight.Run(0.05f);
  play.prey.breaksFree = false;
  CHECK(!fight.Boss().IsHolding());

  // The second round is the last one, with three times ten.
  play.prey.position = {0, Vexx::kSole, 0};
  for (int i = 0; i < 400 && !fight.Boss().IsGone() && !play.Had(Mode::SummonWraiths2); ++i) {
    fight.BeatAll();
    fight.Run(0.2f);
  }
  const auto says = [&](std::string_view name) {
    return std::count_if(play.events.begin(), play.events.end(), [&](const auto& event) { return event.kind == Kind::Says && event.name == name; });
  };
  CHECK(changes(Mode::Scream) == 1 && says("transform1") == 1 && changes(Mode::SummonWraiths) == 3);
  CHECK(changes(Mode::Scream) == 1 && std::count_if(play.events.begin(), play.events.end(), [](const auto& event) { return event.kind == Kind::Calls; }) == 1);
  CHECK(Near(fight.Boss().position[0], -17)); // at the fourth point
  CHECK(fight.Until(Mode::SummonWraithsToSelf, 3) && fight.Living() == 20);
  fight.Run(10);
  CHECK(fight.Living() == 0 && says("BeginFade") == 20);
  CHECK(fight.Is(Mode::SummonWraithsToSelf)); // the level goes on
  fight.Say("mode: summonwraithstoself2");
  fight.Run(1.2f);
  CHECK(fight.Boss().IsGone() && play.Count(Kind::Becomes) == 1);

  // The scene is skipped: wraiths end and Vexx is placed/called to point 3.
  YabuFight skipped;
  skipped.Say("mode: summonwraiths");
  skipped.Run(0.5f);
  skipped.Say("skipcut2");
  skipped.Run(0.1f);
  CHECK(skipped.Living() == 0 && skipped.Boss().IsGone() && skipped.play.Count(Kind::Becomes) == 1 && skipped.play.Count(Kind::Calls) == 1);

  // YabuShadowWraith2 ends immediately once faded below 0.05 opacity (Alpha() < 0.05).
  Play legion(Floor(17));
  const std::size_t boss = legion.all.Add(Yabu(), {15, 0.5f, 0}, 1.5708f);
  const std::size_t wraith = legion.all.Add(Wraith("Bosses: YabuShadowWraith2"), {10, 0.5f, 0}, -1.5708f);
  legion.all.SetRing(boss, {{0, 0, 0}, 16.8f});
  legion.all.Serve(wraith, boss);
  legion.prey.position = {0, Vexx::kSole, 0};
  legion.all.Hear(boss, "GetVexx", &legion.prey);
  for (int i = 0; i < 300 && legion.all.Get(wraith).Mode() != Mode::Attack; ++i)
    legion.Run(1.0f / 60);
  CHECK(legion.all.Get(wraith).Mode() == Mode::Attack && !legion.all.Get(wraith).IsGone());
  legion.all.SetOpacity(wraith, 0.04f);
  legion.Run(1.0f / 60);
  CHECK(legion.all.Get(wraith).IsGone());

  // When Vexx dies, he is glad.
  YabuFight other;
  other.Say("mode: summonwraiths");
  other.Run(3);
  other.play.prey.isThere = false;
  other.Run(0.1f);
  CHECK(other.Is(Mode::Victory));
}

static void TestMonster() {
  std::vector<TextPart> modes;
  for (const char* const name : {"approach", "arise", "attackfirebreathe", "attackinhale", "attackjump", "attackland", "attackslap", "attackstab", "die", "flank", "hitinass",
                                 "hitinface", "hitreaction", "idle", "jumpturn", "onback", "recover", "slaphit", "slapmiss", "stunned", "taunt"}) {
    const std::string_view mode = name;
    modes.push_back(ModeOf(name, mode != "approach" && mode != "flank" && mode != "idle" && mode != "onback" && mode != "stunned"));
  }
  TextPart actor = Actor("Bosses: MonsterYabu", {Value("health", 5), Value("fspeed", 5.5), Value("cfld", 6), Value("cflt", 2.5), Value("gravity", 1)}, std::move(modes));
  actor.parts.push_back(Group("hotps", {Group("hotp", {Value("bone", 60), {"pos", "", {0, 0, 0}, {}}}, "Medallion")}));
  for (TextPart& part : actor.parts)
    if (part.name == "cols")
      part.parts.push_back(Group("coll", {Value("bone", 6), {"pos", "", {0, 0, 0}, {}}, {"size", "", {1, 1, 1}, {}}}, "BONE_HEAD"));
  const auto settings = CreatureSettings::Read(actor, nullptr, 1);
  CHECK(settings && settings->species == Species::YabuMonster && settings->parts.size() == 2);

  Play play{Floor(30)};
  const std::size_t monster = play.all.Add(*settings, {-10, 0.5f, 0}, -1.5708f); // it looks to the middle
  const auto body = [&]() -> const Creature& { return play.all.Get(monster); };
  play.all.SetRing(monster, {{0, 0, 0}, 16.8f});
  play.all.SetParts(monster, {{0, 0.5f, -3}, {0, 0.5f, 2}});
  play.prey.position = {-5, Vexx::kSole, 0};
  play.Run(3);
  CHECK(body().Mode() == Mode::Idle); // until the scene wakes it up
  const auto looks = body().HeadAim(play.prey.position);
  CHECK(looks && looks->bone == 6 && looks->to == play.prey.position && looks->mostUp < looks->mostAside);
  play.all.Hear(monster, "mode: arise", &play.prey);
  play.Run(0.1f);
  CHECK(body().Mode() == Mode::Arise);

  // It stays in the citadel, and uses all its attacks.
  const auto until = [&](Mode mode, float most) {
    for (int i = 0; i < static_cast<int>(most * 60) && body().Mode() != mode; ++i)
      play.Run(1.0f / 60);
    return body().Mode() == mode;
  };
  float walked = 0, longest = 0; // around him, since the last walk that it finished
  for (int i = 0; i < 120 * 60; ++i) {
    const Mode before = body().Mode();
    play.Run(1.0f / 60);
    if (body().Mode() == Mode::Flank)
      longest = std::max(longest, walked += 1.0f / 60);
    else if (before == Mode::Flank && (body().Mode() == Mode::Approach || body().Mode() == Mode::JumpTurn))
      walked = 0;
    CHECK(std::hypot(body().position[0], body().position[2]) < 20);
  }
  CHECK(longest > 1 && longest < 2.6f); // a slap or a stab in the middle does not begin the 2.5 seconds anew (EnterFlankMode)
  CHECK(play.Had(Mode::AttackStab) && play.Had(Mode::AttackSlap) && play.Had(Mode::JumpTurn) && play.Had(Mode::Flank) && play.Count(Kind::Spits) == 0);
  play.all.Hear(monster, "LaunchFireball", &play.prey);
  CHECK(until(Mode::FireBreathe, 60));
  play.Run(0.1f);
  CHECK(play.Count(Kind::Spits) == 1);

  // Only one way hurts it: the head after a slap, the medallion with a kick, and then from above.
  int number = 0;
  const auto strike = [&](AttackKind kind, const Vector& part) {
    Blow blow;
    blow.kind = kind;
    blow.damage = 1;
    blow.radius = 0.2f;
    const float s = std::sin(body().yaw), c = std::cos(body().yaw);
    blow.from = blow.to = vector_math::operator+(body().position, Vector{c * part[0] + s * part[2], part[1], c * part[2] - s * part[0]});
    blow.number = ++number;
    play.all.Strike(blow);
    play.Run(1.0f / 60);
  };
  const Vector head{0, 0.5f, -3}, medallion{0, 0.5f, 2};
  for (int left = 4; left >= 0; --left) {
    for (int i = 0; i < 60 && body().Mode() != Mode::SlapMiss; ++i) { // he stands before it
      if (until(Mode::Flank, 20))
        play.prey.position = {body().position[0] - std::sin(body().yaw) * 5, Vexx::kSole, body().position[2] - std::cos(body().yaw) * 5};
      until(Mode::SlapMiss, 2);
    }
    CHECK(body().Mode() == Mode::SlapMiss);
    strike(AttackKind::Kick, medallion);
    CHECK(body().Mode() == Mode::SlapMiss);
    strike(AttackKind::Slash1, head);
    CHECK(body().Mode() == Mode::HitInFace);
    CHECK(until(Mode::Stunned, 2));
    strike(AttackKind::Slash1, medallion);
    CHECK(body().Mode() == Mode::Stunned);
    strike(AttackKind::Kick, medallion);
    CHECK(body().Mode() == Mode::HitInAss);
    CHECK(until(Mode::OnBack, 2));
    strike(AttackKind::Kick, medallion);
    CHECK(body().Mode() == Mode::OnBack && Near(body().health, static_cast<float>(left + 1)));
    strike(AttackKind::Pound, medallion);
    CHECK(body().Mode() == Mode::HitReaction && Near(body().health, static_cast<float>(left)));
    CHECK(until(left > 0 ? Mode::Recover : Mode::Die, 2));
    strike(AttackKind::Pound, medallion); // only once
    CHECK(Near(body().health, static_cast<float>(left)));
    if (left == 0)
      break;
    CHECK(until(Mode::AttackJump, 2) && until(Mode::AttackLand, 3));
    CHECK(FlatWay(body().position, play.prey.position) < 1.5f); // on him
  }
  play.Run(3);
  CHECK(play.Count(Kind::Died) == 1 && body().IsGone());

  // When he hangs at a ledge it breathes fire at once, whatever its clock says (CMonsterYabu::AttemptAttack).
  for (const bool hangs : {false, true}) {
    Play ledge{Floor(30)};
    const std::size_t one = ledge.all.Add(*settings, {-10, 0.5f, 0}, -1.5708f);
    ledge.all.SetRing(one, {{0, 0, 0}, 16.8f});
    ledge.prey.position = {6, Vexx::kSole, 0};
    ledge.all.Hear(one, "mode: arise", &ledge.prey);
    ledge.prey.isHanging = hangs;
    ledge.Run(4); // its first fire is due after 13 seconds at the earliest
    CHECK(ledge.Had(Mode::Inhale) == hangs);
  }
}

static void TestLastYabu() {
  std::vector<TextPart> modes;
  for (const char* const name : {"deathreaction", "die", "disappear", "idle", "idle2", "inhibitplayer", "missingamulet", "point", "reappear", "scream", "summoncolumn", "summonwraiths", "taunt",
                                 "throwbig", "victory"}) {
    const std::string_view mode = name;
    modes.push_back(ModeOf(name, mode != "idle" && mode != "idle2" && mode != "victory"));
  }
  TextPart actor = Actor("Bosses: NormalYabu2", {Value("health", 1), Value("gravity", 0)}, std::move(modes));
  actor.parts.push_back(Group("hotps", {Group("hotp", {Value("bone", 55), {"pos", "", {0, 0, 0}, {}}}, "wrist_r")}));
  auto settings = CreatureSettings::Read(actor, nullptr, 1);
  CHECK(settings && settings->species == Species::LastYabu && settings->parts.size() == 1);
  for (auto& clip : settings->clips[static_cast<std::size_t>(Mode::ThrowBig)])
    clip.length = 2.7f; // the ball leaves his hand after 1.37 s

  Play play{Floor(30)};
  const std::size_t yabu = play.all.Add(*settings, {18, 2, 0}, 1.5708f);
  const auto body = [&]() -> const Creature& { return play.all.Get(yabu); };
  const std::array<Vector, 6> tops = {{{17, 2, 0}, {8, 2, 15}, {-8, 2, 15}, {-17, 2, 0}, {-8, 2, -15}, {8, 2, -15}}};
  play.all.SetRing(yabu, {{0, 0, 0}, 16.8f});
  play.all.SetPillars(yabu, tops);
  play.all.SetPoints(yabu, tops);
  play.all.SetParts(yabu, {{0, 1, 0}});
  play.prey.position = {0, Vexx::kSole, 0};
  const auto until = [&](Mode mode, float most) {
    for (int i = 0; i < static_cast<int>(most * 60) && body().Mode() != mode; ++i)
      play.Run(1.0f / 60 + 0.0001f);
    return body().Mode() == mode;
  };
  // Vexx looks at him, and strikes the ball when it is near.
  std::uint32_t number = 100;
  const auto strike = [&](AttackKind kind, float turned) {
    for (int i = 0; i < 900; ++i) {
      play.Run(1.0f / 60 + 0.0001f);
      const auto ball = body().BallOfFire();
      if (!ball || Length(*ball - play.prey.position) > 6 || body().Mode() == Mode::DeathReaction)
        continue;
      play.prey.yaw = std::atan2(-body().position[0], -body().position[2]) + turned;
      Blow blow;
      blow.kind = kind;
      blow.damage = 1;
      blow.radius = 5;
      blow.from = blow.to = play.prey.position;
      blow.number = ++number;
      play.all.Strike(blow);
      play.Run(1.0f / 60 + 0.0001f);
      return true;
    }
    return false;
  };

  play.Run(5);
  CHECK(body().Mode() == Mode::Idle && !body().IsAwake()); // the scene after the monster calls him
  play.all.Hear(yabu, "Whatever", &play.prey);
  CHECK(until(Mode::MissingAmulet, 5) && Near(body().position[0], 8) && until(Mode::Idle, 5));
  play.Run(5);
  CHECK(body().Mode() == Mode::Idle);
  play.all.Hear(yabu, "Whatever2", &play.prey);
  CHECK(until(Mode::SummonWraiths, 1) && until(Mode::SummonColumn, 5));
  play.all.Hear(yabu, "RaisePillar", &play.prey);
  play.Run(0.1f);
  CHECK(play.Count(Kind::Raises) == 1);
  CHECK(until(Mode::ThrowBig, 15) && play.Had(Mode::Point) && play.Had(Mode::Scream)); // nobody has come to help him here

  // One slash is enough for the wraiths that he makes now.
  const std::size_t wraith = play.all.Add(Wraith("Bosses: YabuShadowWraith"), {5, 0.5f, 5}, 0);
  play.all.Serve(wraith, yabu);
  Blow slash;
  slash.kind = AttackKind::Slash1;
  slash.damage = 1;
  slash.radius = 1;
  slash.from = slash.to = play.all.Get(wraith).position;
  slash.number = 99;
  play.all.Strike(slash);
  play.Run(0.1f);
  CHECK(play.all.Get(wraith).health <= 0);

  // The ball follows Vexx, and hurts him.
  play.events.clear();
  play.Run(4);
  CHECK(play.Count(Kind::Hurt) >= 1 && play.Count(Kind::Bursts) >= 1 && play.Count(Kind::Topples) == 0);

  // Kicked it bursts; struck to the side it flies away; struck at the pillar it lets it fall.
  play.prey.canBeHurt = false;
  play.events.clear();
  CHECK(strike(AttackKind::Kick, 0) && play.Count(Kind::Bursts) >= 1 && play.Count(Kind::Topples) == 0);
  CHECK(strike(AttackKind::Slash1, 3.1416f));
  const Vector struck = body().BallOfFire().value_or(Vector{});
  play.Run(0.2f);
  const Vector flown = vector_math::operator-(body().BallOfFire().value_or(struck), struck), toHim = vector_math::operator-(play.prey.position, struck);
  CHECK(flown[0] * toHim[0] + flown[2] * toHim[2] > 0.5f); // on past him, not away from him (CYabuBigFireball::HandleAttackFromPlayer)
  play.Run(1);
  CHECK(play.Count(Kind::Topples) == 0 && play.Count(Kind::Hurt) == 0);
  for (int fallen = 1; fallen <= 6; ++fallen) {
    play.events.clear();
    CHECK(strike(AttackKind::Slash1, 0));
    play.Run(2);
    CHECK(play.Count(Kind::Topples) == 1);
    CHECK(body().Mode() == Mode::ThrowBig || body().BallOfFire()); // he does not wait for the pillar: the next ball comes at once
    play.all.Hear(yabu, "mode: disappear", &play.prey);
    CHECK(until(Mode::Reappear, 5));
    CHECK(until(fallen < 6 ? Mode::SummonColumn : Mode::ThrowBig, 5));
  }

  // Without a pillar the ball hits him.
  play.events.clear();
  CHECK(strike(AttackKind::Slash1, 0));
  CHECK(body().Mode() == Mode::DeathReaction && play.Count(Kind::Says) == 1);
  play.Run(6);
  CHECK(body().Mode() == Mode::Die && body().health <= 0 && play.Count(Kind::Died) == 1);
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

// A blow stays where it began for a moment, and not longer.
static void TestLastingBlows() {
  vexxed::LastingBlows blows;
  int strikes = 0;
  const auto count = [&](const Blow&) { ++strikes; };
  Blow blow;
  blow.to = {1, 2, 3};
  blows.Add(blow, 0.3f, true);
  blow.to = {4, 5, 6};
  blows.Add(blow, 0.1f, false);
  blows.Add(blow, 0, true); // this one is over at once
  CHECK(blows.LastWallCheck() == vexxed::Vector({1, 2, 3}));
  blows.Update(0.05f, count);
  CHECK(strikes == 2);
  blows.Update(0.1f, count);
  CHECK(strikes == 3);
  blows.Clear();
  blows.Update(0.01f, count);
  CHECK(strikes == 3 && !blows.LastWallCheck());
}

// Its ground moves up and to the side, and turns by a quarter.
static void TestRide() {
  auto settings = Brute("Creature: Moddax", {Value("capt", 1000), Value("gravity", 1)}, {});
  Play play(Floor(60));
  play.all.Add(settings, {3, 0.5f, 0}, 0);
  play.prey.position = {0, Vexx::kSole, -30};
  play.Run(1);
  const Creature& one = play.all.Get(0);
  const Vector before = one.position;
  CHECK(one.onGround);
  const float yaw = one.yaw;
  play.world.Move(0, PlaceObject({5, 2, 0}, {0, 90, 0}, {1, 1, 1}));
  play.Run(1.0f / 60);
  const Vector wanted = Transform(PlaceObject({5, 2, 0}, {0, 90, 0}, {1, 1, 1}), before);
  CHECK(Length(one.position - wanted) < 0.1f && one.onGround);
  CHECK(std::fabs(std::fabs(std::remainder(one.yaw - yaw, 6.2831853f)) - 1.5707963f) < 0.15f);
}

static void TestCreatureKindGaps() {
  // HobbleTrod reach scales with its size (m_scale.x * 16)
  for (const float scale : {1.0f, 2.0f}) {
    auto settings = Brute("Creature: HobbleTrod", {Value("health", 1), Value("cipt", 3), Value("ccbu", 4.5), Value("ccbb", 5)}, {ModeOf("evade", false), ModeOf("stunnedfar", true)});
    settings.scale = scale;
    Play play(Floor(60));
    play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, -4.8f}; // between 4.0 and sqrt(2)*4.0 (~5.66)
    play.Run(0.1f);
    CHECK(play.all.Get(0).IsHolding() == (scale > 1.5f));
  }

  // BoulderDasher turns fast (4x) toward Vexx while leaping in Attack mode
  {
    auto settings = Brute("Creature: BoulderDasher", {Value("capt", 1000), Value("capd", 5), Value("catt", 100), Value("cipt", 4), Value("cstt", 4), Value("crct", -1), Value("smjh", 3), Value("gravity", 3.5), Value("tspeed", 90)},
                          {ModeOf("preparetojump", true), ModeOf("hitground", true), ModeOf("uncurl", true), ModeOf("recover", true)});
    Play play(Floor(60));
    play.all.Add(settings, {0, 0.5f, 0}, 0);
    play.prey.position = {0, Vexx::kSole, -4};
    const Creature& one = play.all.Get(0);
    for (int i = 0; i < 300 && one.Mode() != Mode::Attack; ++i)
      play.Run(1.0f / 60);
    CHECK(one.Mode() == Mode::Attack);
    const float yawStart = one.yaw;
    play.prey.position = {10, Vexx::kSole, -4}; // moves to the right while dasher is mid-air
    play.Run(0.25f);
    // At 90 deg/s normal, 0.25s would turn at most ~0.39 rad; at 4x it turns much faster (> 0.8 rad)
    CHECK(std::fabs(std::remainder(one.yaw - yawStart, 6.2831853f)) > 0.8f);
  }

  // Ghost appears along 3D camera forward (pitched up) and clamps to patrolHeight (pahd + pahdi); falls back to level if pitched into floor
  {
    const auto settings = Brute("Creature: Whisper", {Value("calt", -1), Value("catt", 5), Value("cpt", 0.5), Value("capd", 7), Value("pahd", 2), Value("pahdi", 1), Value("fspeed", 4), Value("health", 1)},
                                {ModeOf("fadeaway", false)});
    Play up(Floor(60));
    up.all.Add(settings, {20, 1, 0}, 0);
    up.prey.position = {0, 1, 0};
    up.prey.view = Direction({0.8f, 0.6f, 0}, {1, 0, 0});
    float shown = 0;
    for (int i = 0; i < 120 && !up.Had(Mode::Alert); ++i)
      RunGhost(up, 1.0f / 60, shown);
    // Unclamped y = 1 + 0.6*7 = 5.2; excited patrolHeight = pahd(2) + pahdi(1) = 3 -> clamped to m_home[1] + 3 = 4.0
    CHECK(up.Had(Mode::Alert) && Near(up.all.Get(0).position[1], 4.0f, 0.1f));

    Play down(Floor(60));
    down.all.Add(settings, {20, 1, 0}, 0);
    down.prey.position = {0, 1, 0};
    down.prey.view = Direction({0.4f, -0.9f, 0}, {1, 0, 0}); // aims straight into floor
    shown = 0;
    for (int i = 0; i < 120 && !down.Had(Mode::Alert); ++i)
      RunGhost(down, 1.0f / 60, shown);
    CHECK(down.Had(Mode::Alert) && Near(down.all.Get(0).position[1], 1.0f, 0.2f)); // fell back to level
  }

  // Shark pitch clamps to cmup/cmdp
  {
    auto settings = Brute("Creature: Shark", {Value("pahd", 4), Value("pspeed", 90), Value("cpsi", 90), Value("cmup", 20), Value("cmdp", 15), Value("fspeed", 3), Value("catt", 80)}, {ModeOf("recover", false)});
    Play play(Floor(60));
    Water lake;
    lake.place = {{{100, 0, 0, 0}, {0, 40, 0, 0}, {0, 0, 100, 0}}};
    play.world.SetWater({lake});
    play.all.Add(settings, {0, 10, 0}, 0);
    play.prey.isInWater = true;
    play.prey.position = {0, 18, -5}; // steep upward
    play.Run(1);
    const float deg = 180.0f / 3.14159265f;
    CHECK(play.all.Get(0).pitch * deg <= 20.5f && play.all.Get(0).pitch * deg > 15.0f);
    play.prey.position = {0, 2, -5}; // steep downward
    play.Run(1);
    CHECK(play.all.Get(0).pitch * deg >= -15.5f && play.all.Get(0).pitch * deg < -10.0f);
  }
}

int main() {
  TestCreatureKindGaps();
  TestLastingBlows();
  TestMinion();
  TestStarThrower();
  TestFlemblossoms();
  TestCreep();
  TestKrunk();
  TestModdax();
  TestGooBeast();
  TestPuggleAfterTouch();
  TestSmallGoo();
  TestFlightPath();
  TestGuard();
  TestGhosts();
  TestTurnsFirst();
  TestLean();
  TestHobbleTrod();
  TestFlopper();
  TestBlastBugs();
  TestSliph();
  TestStone();
  TestShark();
  TestBoulderDasher(0, 0);
  TestBoulderDasher(1, 1);
  TestWayPoints();
  TestWalkOnWays();
  TestRex();
  TestRide();
  TestSumo();
  TestFirstSumo();
  TestMummy();
  TestYabu();
  TestMonster();
  TestLastYabu();
  TestFlyingThings();
  if (failures == 0)
    std::printf("All checks passed.\n");
  return failures == 0 ? 0 : 1;
}
