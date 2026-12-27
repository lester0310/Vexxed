// Tests of the link runner, with links made here.
#include "game/link_runner.hpp"
#include "link_builder.hpp"

#include <cstdio>
#include <deque>
#include <functional>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

struct Host : LinkHost {
  std::string log; // the parameter "n" of each event
  std::string mode;
  std::uint32_t lastOther = 0;
  int loop = 1;
  std::deque<float> rolls; // empty: the middle
  std::function<void(const LinkEvent&)> then;

  void Happen(const LinkEvent& event, std::uint32_t other) override {
    log += event.parameters.Text("n");
    lastOther = other;
    if (then)
      then(event);
  }
  std::optional<bool> Holds(const LinkCondition& condition, std::uint32_t) override {
    const int answer = condition.parameters.Integer("is");
    return answer == 2 ? std::nullopt : std::optional(answer == 1);
  }
  std::string_view Mode() const override { return mode; }
  int AnimationLoop() const override { return loop; }
  float Random(float low, float high) override {
    if (rolls.empty())
      return (low + high) / 2;
    const float roll = rolls.front();
    rolls.pop_front();
    return roll;
  }
  std::string Take() { return std::exchange(log, {}); }
};

static TextPart Say(const std::string& name, Parts parts = {}) {
  parts.push_back(Words("n", name));
  return Event("Hide", std::move(parts));
}
static LinkSet Set(Parts links) { return ReadLinks(Group("actor", std::move(links))); }
static std::string Fire(LinkRunner& runner, Host& host, const LinkTrigger& trigger) {
  runner.Handle(trigger, host);
  return host.Take();
}
static std::string Once(const TextPart& cause, const LinkTrigger& trigger) {
  const LinkSet set = Set({LinkOf(cause, {Say("x")})});
  LinkRunner runner(&set, nullptr);
  Host host;
  return Fire(runner, host, trigger);
}

static void TestOrder() {
  const LinkSet object = Set({LinkOf(Cause("Setup"), {Say("a"), Say("b", {Value("ed", 1)}), Say("c")}), LinkOf(Cause("Died"), {Say("x")}),
                              LinkOf(Cause("Setup"), {Say("d")})});
  TypeLinks type;
  type.links = Set({LinkOf(Cause("Setup"), {Say("e")})});
  LinkRunner runner(&object, &type);
  Host host;
  LinkTrigger setup{CauseKind::Setup};
  setup.other = 42;
  CHECK(runner.Has(CauseKind::Died) && !runner.Has(CauseKind::Name));
  CHECK(Fire(runner, host, setup) == "acde" && host.lastOther == 42 && runner.Waiting() == 1);
  host.lastOther = 0;
  runner.Advance(0.5f, host);
  CHECK(host.Take().empty());
  runner.Advance(0.5f, host);
  CHECK(host.Take() == "b" && host.lastOther == 42 && runner.Waiting() == 0);
  LinkRunner nothing(nullptr, nullptr);
  nothing.Handle(setup, host);
  nothing.Advance(1, host);
  nothing.AdvanceAnimation("x", 0, 1, host);
  CHECK(host.Take().empty());
}

static void TestRepeats() {
  Host host;
  const LinkSet set = Set({LinkOf(Cause("Setup"), {Say("a", {Value("er", 3)}), Say("b", {Value("er", 3), Value("ed", 1)})}),
                           LinkOf(Cause("Died"), {Say("c", {Value("er", -1), Value("ed", 1)})}),
                           LinkOf(Cause("Taken"), {Say("d", {Value("er", -1)})})});
  LinkRunner runner(&set, nullptr);
  CHECK(Fire(runner, host, {CauseKind::Setup}) == "ab"); // without a delay: only once
  runner.Advance(1, host);
  CHECK(host.Take() == "b");
  runner.Advance(5, host);
  CHECK(host.Take() == "b" && runner.Waiting() == 0);
  CHECK(Fire(runner, host, {CauseKind::Died}) == "c");
  runner.Advance(3.5f, host);
  CHECK(host.Take() == "ccc" && runner.Waiting() == 1);
  runner.Clear();
  CHECK(runner.Waiting() == 0);
  CHECK(Fire(runner, host, {CauseKind::Taken}).empty()); // for ever without a delay: once per frame, never stuck
  runner.Advance(1, host);
  CHECK(host.Take() == "d");
  const LinkSet tiny = Set({LinkOf(Cause("Setup"), {Say("e", {Value("er", -1), Value("ed", 1e-30)})})});
  LinkRunner fast(&tiny, nullptr);
  fast.Handle({CauseKind::Setup}, host);
  fast.Advance(1, host);
  CHECK(host.Take().size() < 2000);
}

static void TestDelayRange() {
  Host host;
  const LinkSet set = Set({LinkOf(Cause("Setup"), {Say("a", {Value("ed", 1), Value("ex", 0.5)})})});
  LinkRunner runner(&set, nullptr);
  host.rolls = {0.4f};
  runner.Handle({CauseKind::Setup}, host);
  runner.Advance(1.3f, host);
  CHECK(host.Take().empty());
  runner.Advance(0.2f, host);
  CHECK(host.Take() == "a");
}

static void TestChance() {
  Host host;
  const LinkSet one = Set({LinkOf(Cause("Setup"), {Say("a", {Value("ep", 30)}), Say("b", {Value("ep", 30)}), Say("c"), Say("d", {Value("ep", 40)})})});
  LinkRunner runner(&one, nullptr);
  for (const auto& [roll, expected] : {std::pair{10.0f, "ac"}, {30.0f, "ac"}, {50.0f, "bc"}, {90.0f, "cd"}}) {
    host.rolls = {roll};
    CHECK(Fire(runner, host, {CauseKind::Setup}) == expected && host.rolls.empty());
  }
  const LinkSet each = Set({LinkOf(Cause("Setup"), {Say("a", {Value("ep", -30)}), Say("b", {Value("ep", -30)}), Say("c", {Value("ep", -50), Value("ed", 1)})})});
  LinkRunner second(&each, nullptr);
  host.rolls = {20, 40, 60};
  CHECK(Fire(second, host, {CauseKind::Setup}) == "a" && second.Waiting() == 1);
  host.rolls = {50};
  second.Advance(1, host);
  CHECK(host.Take() == "c");
  host.rolls = {90, 90, 10}; // a delayed event with a chance can also happen at once
  CHECK(Fire(second, host, {CauseKind::Setup}) == "c" && second.Waiting() == 1);
}

static void TestModeAndLoop() {
  Host host;
  const LinkSet set = Set({LinkOf(Cause("Setup", {Words("cm", "Walk")}), {Say("a")}),
                           LinkOf(Cause("Setup"), {Say("b", {Words("mode", "RUN")}), Say("c", {Value("el", 2)}), Say("d", {Value("el", -2)})})});
  LinkRunner runner(&set, nullptr);
  host.mode = "walk";
  CHECK(Fire(runner, host, {CauseKind::Setup}) == "ad");
  host.mode = "run";
  host.loop = 2;
  CHECK(Fire(runner, host, {CauseKind::Setup}) == "bcd");
  host.loop = 3;
  CHECK(Fire(runner, host, {CauseKind::Setup}) == "b");
}

static void TestRecharge() {
  Host host;
  const LinkSet set = Set({LinkOf(Cause("Setup", {Value("cr", 1)}), {Say("a")}), LinkOf(Cause("Setup", {Value("cr", -1)}), {Say("b")})});
  LinkRunner runner(&set, nullptr);
  CHECK(Fire(runner, host, {CauseKind::Setup}) == "ab" && Fire(runner, host, {CauseKind::Setup}).empty());
  runner.Advance(0.5f, host);
  CHECK(Fire(runner, host, {CauseKind::Setup}).empty());
  runner.Advance(0.5f, host);
  CHECK(Fire(runner, host, {CauseKind::Setup}) == "a");
}

static void TestConditions() {
  // The rule, the answers of the conditions (2: the object is missing), and whether it happens
  const struct { int rule; std::vector<int> answers; bool happens; } cases[] = {
      {0, {}, true}, {0, {1, 1}, true}, {0, {1, 0}, false}, {0, {1, 2}, false}, {1, {}, true}, {1, {0, 1}, true}, {1, {0, 2}, false},
      {1, {2, 1}, true}, {2, {0, 2}, true}, {2, {0, 1}, false}, {2, {}, true}};
  for (const auto& test : cases) {
    Parts events{Say("x")};
    for (const int answer : test.answers)
      events.push_back(Event("lc_ch", {Value("is", answer)}));
    const LinkSet set = Set({LinkOf(Cause("Setup", {Value("cc", test.rule)}), events)});
    LinkRunner runner(&set, nullptr);
    Host host;
    CHECK(Fire(runner, host, {CauseKind::Setup}) == (test.happens ? "x" : ""));
  }
}

static void TestTime() {
  Host host;
  TypeLinks type;
  type.timed.push_back({"$\\Data\\Walk.anm", 0, Set({LinkOf(Cause("Time", {Value("time", 0), Value("cr", -1)}), {Say("a")}),
                                                     LinkOf(Cause("Time", {Value("time", 5)}), {Say("b")}), LinkOf(Cause("Time", {Value("time", 9)}), {Say("c")})})});
  type.timed.push_back({"", 2, Set({LinkOf(Cause("Time", {Value("time", 1)}), {Say("t")})})});
  LinkRunner runner(nullptr, &type);
  const auto play = [&](float from, float to) {
    runner.AdvanceAnimation("$/data/walk.anm", from, to, host);
    return host.Take();
  };
  CHECK(play(0, 5) == "a" && play(5, 8) == "b" && play(5, 5).empty() && play(8, 1) == "ac");
  runner.AdvanceAnimation("other", 0, 100, host);
  CHECK(host.Take().empty());
  std::string clock;
  for (int i = 0; i < 16; ++i) {
    runner.Advance(0.5f, host);
    const std::string said = host.Take();
    clock += said.empty() ? "." : said;
  }
  CHECK(clock == "..t...t...t...t."); // every 2 seconds
}

static void TestCauses() {
  LinkTrigger hit{CauseKind::Collided};
  hit.kinds = 6;
  hit.type = "$/Data/Rock.atr";
  hit.objectName = "Big";
  hit.bits = 3;
  CHECK(Once(Cause("Collided"), hit) == "x" && Once(Cause("Collided"), {CauseKind::Collided}) == "x");
  CHECK(Once(Cause("Collided", {Value("types", 4), Words("s", "$\\data\\rock.atr"), Words("n", "big")}), hit) == "x");
  LinkTrigger plain = hit;
  plain.type = "data\\rock.atr"; // as the port names it
  CHECK(Once(Cause("Collided", {Words("s", "$/Data\\Rock.atr")}), plain) == "x");
  CHECK(Once(Cause("Collided", {Words("s", "$/Data\\Stone.atr")}), plain) == "");
  CHECK(Once(Cause("Collided", {Value("types", 1)}), hit).empty() && Once(Cause("Collided", {Words("n", "Small")}), hit).empty());
  CHECK(Once(Cause("Collided", {Value("many", 9), Value("monly", 3), Value("mnever", 4)}), hit) == "x");
  CHECK(Once(Cause("Collided", {Value("monly", 5)}), hit).empty() && Once(Cause("Collided", {Value("mnever", 2)}), hit).empty());

  LinkTrigger mode{CauseKind::ModeChange};
  mode.name = "Run";
  mode.previousName = "Walk";
  CHECK(Once(Cause("ModeChange", {Words("old", ""), Words("new", "run")}), mode) == "x" && Once(Cause("ModeChange", {Words("old", "run")}), mode).empty());
  LinkTrigger name{CauseKind::Name};
  name.name = "Hello";
  CHECK(Once(Cause("Name", {Words("name", "hello")}), name) == "x" && Once(Cause("Name"), name).empty());

  LinkTrigger counter{CauseKind::Counter};
  counter.number = 2, counter.value = 5, counter.previous = 4;
  CHECK(Once(Cause("Counter", {Value("n", 2), Value("v", 5), Value("c", 0)}), counter) == "x");
  CHECK(Once(Cause("Counter", {Value("n", 2), Value("v", 5), Value("ov", 5), Value("oc", 2)}), counter) == "x");
  CHECK(Once(Cause("Counter", {Value("n", 1), Value("v", 5)}), counter).empty() && Once(Cause("Counter", {Value("n", 2), Value("v", 6)}), counter).empty());

  LinkTrigger damage{CauseKind::Damaged};
  damage.number = 3, damage.health = 0;
  CHECK(Once(Cause("Damaged", {Value("k", 8), Value("healthcondition", 1)}), damage) == "x");
  CHECK(Once(Cause("Damaged", {Value("nk", 8)}), damage).empty() && Once(Cause("Damaged", {Value("healthcondition", 5)}), damage).empty());

  LinkTrigger path{CauseKind::PathArrive};
  path.number = 7, path.value = 7;
  CHECK(Once(Cause("PathArrive"), path) == "x" && Once(Cause("PathArrive", {Value("node", -1)}), path) == "x");
  CHECK(Once(Cause("PathArrive", {Value("node", 6)}), path).empty() && Once(Cause("PathArrive", {Words("pn", "a")}), path).empty());

  LinkTrigger blow{CauseKind::HitByVexx};
  blow.number = 2, blow.bits = 1 | 8 | 32;
  CHECK(Once(Cause("JHit"), blow) == "x" && Once(Cause("JHit", {Value("atta", 2), Value("kind", 1)}), blow) == "x");
  CHECK(Once(Cause("JHit", {Value("over", 2)}), blow).empty() && Once(Cause("JHit", {Value("over", 1)}), blow).empty()); // it switches itself off
  CHECK(Once(Cause("JHit", {Value("atta", 1)}), blow).empty() && Once(Cause("JHit", {Value("kind", 2)}), blow).empty());
}

static void TestCircles() {
  // An event that causes itself, and one that clears the runner
  const LinkSet set = Set({LinkOf(Cause("Setup"), {Say("a")}), LinkOf(Cause("Died"), {Say("b", {Value("ed", 1), Value("er", -1)})})});
  LinkRunner runner(&set, nullptr);
  Host host;
  host.then = [&](const LinkEvent&) { runner.Handle({CauseKind::Setup}, host); };
  runner.Handle({CauseKind::Setup}, host);
  CHECK(host.Take().size() < 100);
  host.then = nullptr;
  runner.Handle({CauseKind::Died}, host);
  runner.Handle({CauseKind::Died}, host);
  host.Take();
  host.then = [&](const LinkEvent&) {
    host.then = nullptr;
    runner.Clear();
    runner.Handle({CauseKind::Died}, host);
  };
  runner.Advance(1, host);
  CHECK(host.Take() == "bb" && runner.Waiting() == 1);
}

int main() {
  TestOrder();
  TestRepeats();
  TestDelayRange();
  TestChance();
  TestModeAndLoop();
  TestRecharge();
  TestConditions();
  TestTime();
  TestCauses();
  TestCircles();
  std::printf(failures == 0 ? "ok\n" : "%d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
