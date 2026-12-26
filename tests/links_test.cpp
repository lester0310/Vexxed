// Tests of the reader for links, with links made here.
#include "files/links.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

static void TestValues() {
  const LinkSet set = ReadLinks(Group("actor", {
      LinkOf(Cause("setup", {Words("cm", "Walk"), Value("cr", -1), Value("cc", 1), Value("time", 3)}),
             {Event("LC_CH", {Value("lct", 2), Value("lcg", 1), Value("targetid", 77), Value("ch", 4)}),
              Event("play SOUND", {Value("ed", -30), Value("ex", 0.5), Value("ep", -40), Value("er", 3), Value("el", -2),
                                   Value("es", 21), Words("ea", "Door"), Value("ee", 2), Value("hpx", 5), Words("mode", "Run"),
                                   Value("targetid", -1), Words("comment", "x"), Words("soundfile", "S=1")})})}));
  CHECK(set.All().size() == 1 && set.Has(CauseKind::Setup) && !set.Has(CauseKind::Time));
  if (set.All().size() != 1)
    return;
  const Link& link = set.All()[0];
  CHECK(link.cause.mode == "Walk" && link.cause.recharge == -1 && link.cause.rule == LinkCause::Rule::Any);
  CHECK(link.conditions.size() == 1 && link.conditions[0].kind == ConditionKind::Channel);
  CHECK(link.conditions[0].target == LinkTarget::Player && link.conditions[0].id == 77);
  CHECK(link.conditions[0].parameters.Integer("ch") == 4 && !link.conditions[0].parameters.Has("lcg"));
  CHECK(link.events.size() == 1);
  const LinkEvent& event = link.events[0];
  CHECK(event.kind == EventKind::PlaySound && Near(event.delay, 0.5f) && Near(event.delayRange, 0.5f));
  CHECK(event.chance == -40 && event.repeats == 2 && event.loop == -2 && event.hotPoint == 5 && event.mode == "Run");
  CHECK(event.target == LinkTarget::Named && event.targetName == "Door" && event.source == LinkTarget::Player);
  CHECK(event.id == 0xFFFFFFFFu && event.parameters.values.size() == 1 && event.parameters.Text("soundfile") == "S=1");
  CHECK(event.parameters.Number("missing", 7) == 7 && event.parameters.Text("missing").empty());
}

static void TestDefaults() {
  const LinkSet set = ReadLinks(Group("actor", {LinkOf(Cause("Died"), {Event("Hide"), Event("Hide", {Value("er", 1)}),
                                                                      Event("Hide", {Value("er", -5)})})}));
  CHECK(set.All().size() == 1 && set.All()[0].events.size() == 3);
  if (set.All().empty() || set.All()[0].events.size() != 3)
    return;
  const LinkEvent& event = set.All()[0].events[0];
  CHECK(event.repeats == 0 && event.hotPoint == -1 && event.delay == 0 && event.target == LinkTarget::Object && event.id == 0);
  CHECK(set.All()[0].events[1].repeats == 0 && set.All()[0].events[2].repeats == -1);
}

static void TestVariants() {
  LinkNotes notes;
  // Each cause gets one event.
  const LinkSet pair = ReadLinks(Group("actor", {LinkOf(Cause("Turned <on><off>", {Value("cr", 2)}),
                                                       {Event("lc_ch"), Event("Turn <on><off>", {Value("targetid", 9)})})}), &notes);
  CHECK(pair.All().size() == 2 && notes.unpaired == 0);
  if (pair.All().size() == 2) {
    CHECK(pair.All()[0].cause.kind == CauseKind::TurnedOn && pair.All()[0].events[0].kind == EventKind::TurnOn);
    CHECK(pair.All()[1].cause.kind == CauseKind::TurnedOff && pair.All()[1].events[0].kind == EventKind::TurnOff);
    CHECK(pair.All()[1].events[0].id == 9 && pair.All()[1].cause.recharge == 2 && pair.All()[1].events[0].name == "Turn off");
    CHECK(pair.All()[0].conditions.size() == 1 && pair.All()[1].conditions.empty()); // as in the original
  }
  // One cause gets all; the rest of the name stays.
  const LinkSet one = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("Turn <on><off> collision")})}), &notes);
  CHECK(one.All().size() == 1 && one.All()[0].events.size() == 2 && one.All()[0].events[1].kind == EventKind::TurnOffCollision);
  const LinkSet more = ReadLinks(Group("actor", {LinkOf(Cause("<Entered><Exited>"), {Event("Hide"), Event("Unhide"), Event("Fall")})}), &notes);
  CHECK(more.All().size() == 2 && more.All()[1].events.size() == 1 && notes.unpaired == 1);
  const LinkSet fewer = ReadLinks(Group("actor", {LinkOf(Cause("<Entered><Exited>"), {Event("Hide")})}), &notes);
  CHECK(fewer.All().size() == 1 && notes.unpaired == 2);
  const LinkSet open = ReadLinks(Group("actor", {LinkOf(Cause("Turned <on"), {Event("Hide")})}), &notes);
  CHECK(open.All().size() == 1 && open.All()[0].cause.kind == CauseKind::TurnedOn);
}

static void TestUnknown() {
  LinkNotes notes;
  const LinkSet set = ReadLinks(Group("actor", {LinkOf(Cause("Sneezed"), {Event("Hide")}),
                                                LinkOf(Cause("Setup"), {Event("Dance", {Value("x", 1)}), Event("lc_moon"), Event("Hide")}),
                                                LinkOf(Cause("Setup"), {})}), &notes);
  CHECK(set.All().size() == 2 && notes.withoutEvents == 1);
  CHECK(notes.unknownCauses["Sneezed"] == 1 && notes.unknownEvents["Dance"] == 1 && notes.unknownConditions["lc_moon"] == 1);
  if (set.All().size() == 2) {
    CHECK(set.All()[0].cause.kind == CauseKind::Unknown && set.All()[0].cause.name == "Sneezed");
    CHECK(set.All()[1].events.size() == 2 && set.All()[1].events[1].name == "Dance" && set.All()[1].conditions.size() == 1);
  }
}

static void TestConsoles() {
  LinkNotes notes;
  const auto event = [](double consoles) { return Event("Hide", {Value("ef", consoles)}); };
  const LinkSet set = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {event(0), event(8), event(14), event(12), event(9), event(1), event(4), event(16)}),
                                                LinkOf(Cause("Died", {Value("cp", 4)}), {event(0)}), LinkOf(Cause("Died", {Value("cp", 1)}), {event(0)}),
                                                LinkOf(Cause("Taken"), {event(16)})}), &notes);
  CHECK(set.All().size() == 2 && notes.otherConsoleLinks == 1 && notes.otherConsoleEvents == 5 && notes.withoutEvents == 1);
  const auto [begin, end] = set.Range(CauseKind::Setup);
  CHECK(end - begin == 1 && set.All()[begin].events.size() == 4);
}

static void TestTypes() {
  const Parts file{Group("actor", {
      Group("hotps", {Group("hotp", {Words("link", "Hand")}, "Glow")}), // the name of a bone, not a link
      Group("links", {LinkOf(Cause("Time", {Value("time", 1)}), {Event("Hide")}), LinkOf(Cause("Collided"), {Event("Fall")}),
                      LinkOf(Cause("Time", {Value("time", 2)}), {Event("Hide")})}),
      Group("link_lists", {Group("links", {LinkOf(Cause("Time", {Value("time", 12.5)}), {Event("Play sound")})}, "$/Data\\Walk.anm"),
                           Group("links", {Value("anim_time", 4), LinkOf(Cause("Time", {Value("time", 3)}), {Event("Hide")})})})})};
  const TypeLinks type = ReadTypeLinks(file);
  CHECK(type.links.All().size() == 3 && type.links.All()[0].cause.kind == CauseKind::Collided);
  CHECK(type.links.Range(CauseKind::Time) == std::pair(std::size_t{1}, std::size_t{3}));
  CHECK(type.links.All().size() == 3 && type.links.All()[1].cause.time == 1 && type.links.All()[2].cause.time == 2);
  const LinkSet* walk = type.FindAnimation("$\\data/walk.ANM");
  CHECK(walk && walk->All().size() == 1 && walk->All()[0].cause.time == 12.5f && !type.FindAnimation("") && !type.FindAnimation("x"));
  // The place on the developers' computers before "data" does not matter.
  CHECK(type.FindAnimation("data\\walk.anm") == walk && type.FindAnimation("Y:\\Data\\Walk.anm") == walk);
  CHECK(type.Clock() && type.Clock()->duration == 4);
  CHECK(ReadTypeLinks({}).links.Empty() && !ReadTypeLinks({}).Clock());
}

// Numbers that make no sense, and parts of the wrong kind.
static void TestDamaged() {
  for (const double bad : {std::nan(""), std::numeric_limits<double>::infinity(), -1e300, 1e300, -1e10, 4e9}) {
    Parts values;
    for (const char* name : {"ed", "ex", "ep", "er", "el", "es", "ee", "ef", "hpx", "targetid"})
      if (name[1] != 'f')
        values.push_back(Value(name, bad));
    const LinkSet set = ReadLinks(Group("actor", {LinkOf(Cause("Time", {Value("time", bad), Value("cr", bad), Value("cc", bad), Value("v", bad)}),
                                                         {Event("Hide", values), Event("lc_ch", {Value("lct", bad), Value("targetid", bad)})})}));
    CHECK(set.All().size() == 1);
    if (set.All().empty() || set.All()[0].events.empty())
      continue;
    const LinkEvent& event = set.All()[0].events[0];
    CHECK(std::isfinite(event.delay) && event.delay >= 0 && std::isfinite(event.chance) && event.target == LinkTarget::Object);
    CHECK(std::isfinite(set.All()[0].cause.time) && set.All()[0].cause.rule == LinkCause::Rule::All);
    static_cast<void>(set.All()[0].cause.parameters.Integer("v"));
    static_cast<void>(set.All()[0].cause.parameters.Bits("v"));
  }
  LinkNotes notes;
  const LinkSet odd = ReadLinks(Group("actor", {Group("link", {}), Words("link", "Bone"), Group("link", {Words("events", "x"), Words("cause", "")}),
                                                Group("link", {Event("Hide")}), LinkOf(Cause("<><"), {Event("<")})}), &notes);
  CHECK(odd.All().size() == 2); // both without a known cause
}

static void TestComparisons() {
  CHECK(TestFloat(6, 2, 1, 3) && !TestFloat(7, 2, 1, 3) && TestFloat(5, 1, 1, 0) && !TestFloat(4, 1, 1, 0) && TestFloat(99, 0, 1, 1));
  CHECK(TestInteger(6, 3, 1, 3) && !TestInteger(6, 2, 1, 3) && TestInteger(7, 2, 1, 3) && TestInteger(8, 2, 1, 3) && TestInteger(9, 4, 1, 3));
}

int main() {
  TestValues();
  TestDefaults();
  TestVariants();
  TestUnknown();
  TestConsoles();
  TestTypes();
  TestDamaged();
  TestComparisons();
  std::printf(failures == 0 ? "ok\n" : "%d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
