// Tests of what the level editor makes for the player: paths, zones, puzzles, portals and the arenas of bosses.
#include "editor/arenas.hpp"
#include "editor/challenges.hpp"
#include "editor/link_parts.hpp"
#include "editor/own_models.hpp"
#include "editor/path_edit.hpp"
#include "editor/puzzles.hpp"
#include "editor/walked.hpp"
#include "editor/world_objects.hpp"

#include "files/custom_worlds.hpp"
#include "files/links.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace vexxed;
using namespace vexxed::editor;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.01f) { return std::fabs(a - b) < most; }
static bool Near(const Vector& a, const Vector& b) { return Near(a[0], b[0]) && Near(a[1], b[1]) && Near(a[2], b[2]); }

constexpr char kPlatform[] = "data\\actors\\platforms\\a\\a.atr", kEnemy[] = "data\\actors\\creatures\\b\\b.atr";

static Key AddThing(LevelDocument& document, const char* type, const Vector& place, const char* name = "thing") { return document.Add(NewObject(type, name, place), ""); }

struct Event {
  std::string cause, kind;
  long long target;
  const TextNode* node;
  double rest; // CR of the cause
};
static std::vector<Event> EventsOf(const LevelDocument& document, Key key) {
  std::vector<Event> out;
  const NodePtr node = document.Find(key);
  for (const TextNode& link : node->parts)
    if (IsLink(link))
      for (const TextNode& event : link.Find("events")->parts)
        out.push_back({CauseOf(link)->text, event.text, static_cast<long long>(NumberOf(event, "targetid")), &event, NumberOf(*CauseOf(link), "cr")});
  return out;
}

static void TestPaths() {
  LevelDocument document;
  const Key platform = AddThing(document, kPlatform, {1, 2, 3});
  const Key path = AddPath(document, platform, {0, 6, 0}, 1);
  CHECK(PathOf(document, platform) == path);
  const auto now = [&]() -> const TextNode& { return *document.Find(path); };
  const auto curve = CurveOf(now());
  CHECK(curve && curve->IsAbsolute() && curve->Kind() == LevelPath::Type::ThereAndBack && Near(curve->Length(), 4)); // 6 m at 3 m/s, twice
  CHECK(Near(curve->Position(0), {1, 2, 3}) && Near(curve->Position(1), {1, 5, 3}));
  CHECK(IsStraight(now()) && Near(SpeedOf(now()), 3));

  InsertPoint(document, path, 2, {13, 8, 3}, 2); // at the end
  InsertPoint(document, path, 1, {1, 4, 3}, 3);  // between
  CHECK(PointsOf(now()).size() == 4 && Near(PointsOf(now())[1], {1, 4, 3}) && Near(PointsOf(now())[3], {13, 8, 3}));
  CHECK(Near(SpeedOf(now()), 3) && Near(TimesOf(now(), 3).travel, 4));
  document.Change({path}, [](TextNode& node) {
    SetTimes(node, 1, {TimesOf(node, 1).travel, 2});
    SetSpeed(node, 6);
  }, "");
  CHECK(Near(TimesOf(now(), 3).travel, 2) && Near(TimesOf(now(), 1).pause, 2)); // a change of the speed leaves the pauses
  document.Change({path}, [](TextNode& node) { SetStraight(node, false); }, "");
  CHECK(!IsStraight(now()) && Near(SpeedOf(now()), 6, 0.2f));
  RemovePoint(document, path, 0);
  RemovePoint(document, path, 0);
  RemovePoint(document, path, 0); // two stay
  CHECK(PointsOf(now()).size() == 2);

  document.Change({platform}, [](TextNode& node) { SetWaitsForLink(node, true); SetWaitsForLink(node, true); }, "");
  CHECK(WaitsForLink(*document.Find(platform)) && EventsOf(document, platform).size() == 1);
  LeavePath(document, platform, 4);
  CHECK(!PathOf(document, platform) && !document.Find(path) && !WaitsForLink(*document.Find(platform)));
  document.Undo(); // all in one step
  CHECK(PathOf(document, platform) == path && WaitsForLink(*document.Find(platform)));
}

static void TestZones() {
  LevelDocument document;
  NewZone zone;
  zone.zone = Zone::Water;
  zone.ground = {0, 10, 0};
  const auto water = AddZone(document, zone, 1);
  CHECK(water.size() == 2 && Near(VectorOf(*document.Find(water[0]), "pos"), {0, 12, 0}) && Near(VectorOf(*document.Find(water[1]), "pos"), {0, 14, 0}));
  CHECK(Setting(*document.Find(water[0]), "drag") == 2);
  zone.zone = Zone::Camera;
  zone.toCamera = {0, 1, -1}; // from above, on the side of smaller z
  zone.distance = 12;
  const auto camera = AddZone(document, zone, 2);
  const TextNode& direction = *document.Find(camera[1]);
  // The game puts the camera to where its own z axis comes from.
  const Matrix place = PlaceObject({}, VectorOf(direction, "rot"), VectorOf(direction, "scale", {1, 1, 1}));
  CHECK(Near(Transform(place, {0, 0, -1}), Direction(zone.toCamera, {}) * 12));
  const auto events = EventsOf(document, camera[0]);
  CHECK(events.size() == 2 && events[0].kind == "Turn on" && events[1].kind == "Turn off" && events[0].target == IdOf(direction));
  zone.zone = Zone::Death;
  CHECK(Setting(*document.Find(AddZone(document, zone, 3)[0]), "ad_td") >= 100);
}

static void TestPuzzles() {
  const HeightOf height = [](const std::string&) { return 0.2f; };
  std::string error;
  LevelDocument document;
  const Key door = AddThing(document, kPlatform, {5, 0, 0}, "door");
  Puzzle puzzle;
  CHECK(!MakePuzzle(document, puzzle, {}, height, error, 1) && !error.empty()); // nothing opens
  puzzle.results = {door};
  puzzle.back = 10;
  const auto button = MakePuzzle(document, puzzle, {}, height, error, 2);
  CHECK(button && button->size() == 2);
  auto events = EventsOf(document, button->front());
  CHECK(events.size() == 3 && events[0].cause == "Platform" && events[0].target == IdOf(*document.Find(door)));
  CHECK(NumberOf(*events[0].node, "v") == 3 && NumberOf(*events[1].node, "v") == -3 && NumberOf(*events[1].node, "ed") == 10 && events[0].rest > 10);

  puzzle = {};
  puzzle.when = When::Defeated;
  puzzle.then = Then::Appear;
  puzzle.results = {door};
  puzzle.causes = {door};
  CHECK(!MakePuzzle(document, puzzle, {}, height, error, 3)); // a door is no enemy
  puzzle.causes = {AddThing(document, kEnemy, {}), AddThing(document, kEnemy, {}), AddThing(document, kEnemy, {})};
  puzzle.count = 2;
  const auto counter = MakePuzzle(document, puzzle, {}, height, error, 4);
  CHECK(counter && Setting(*document.Find(counter->front()), "counters") == 1 && Setting(*document.Find(door), "hide") == -1);
  const long long id = IdOf(*document.Find(counter->front()));
  for (const Key enemy : puzzle.causes) {
    const auto died = EventsOf(document, enemy);
    CHECK(died.size() == 1 && died[0].cause == "Died" && died[0].kind == "CounterE" && died[0].target == id);
  }
  events = EventsOf(document, counter->front());
  CHECK(events.size() == 1 && events[0].kind == "Unhide" && events[0].rest == -1);
  for (const TextNode& link : document.Find(counter->front())->parts)
    if (const TextNode* const cause = CauseOf(link, "Counter"))
      CHECK(NumberOf(*cause, "v") == 2);

  puzzle = {};
  puzzle.then = Then::Go;
  puzzle.results = {door};
  CHECK(!MakePuzzle(document, puzzle, {}, height, error, 5)); // it has no path
  AddPath(document, door, {0, 5, 0}, 6);
  CHECK(MakePuzzle(document, puzzle, {}, height, error, 7) && WaitsForLink(*document.Find(door)));
}

static std::size_t CountEvents(const LevelDocument& document, const char* name) {
  std::size_t out = 0;
  for (const Entry& entry : document.All())
    for (const TextNode& part : entry.node->parts)
      if (const TextNode* const events = IsLink(part) ? part.Find("events") : nullptr)
        out += static_cast<std::size_t>(std::count_if(events->parts.begin(), events->parts.end(), [&](const TextNode& event) { return SameName(event.text, name); }));
  return out;
}

static void TestChallenges() {
  LevelDocument document = EmptyLevel();
  const Message message{"Mind the gap", 4, true};
  const Key sign = AddMessage(document, message, {}, 1);
  CHECK(MessageOf(*document.Find(sign)) == message);
  document.Change({sign}, [&](TextNode& node) { SetMessage(node, {"Hello", 2, false}); }, "");
  CHECK((MessageOf(*document.Find(sign)) == Message{"Hello", 2, false}) && CountEvents(document, "jmsg") == 1);
  const Key checkpoint = AddCheckpoint(document, {1, 0, 0}, 90, 2);
  CHECK(IsCheckpoint(*document.Find(checkpoint)) && !IsCheckpoint(*document.Find(sign)) && !MessageOf(*document.Find(checkpoint)));

  const char* const podling = "data\\actors\\creatures\\pod_people\\podling\\podling.atr";
  const Key a = AddThing(document, podling, {}), b = AddThing(document, podling, {}), heart = AddThing(document, kHeart, {});
  const auto height = [](const std::string&) { return 0.0f; };
  std::string error;
  const std::size_t before = document.All().size();
  for (const Waves& wrong : {Waves{}, Waves{{{a}, {a}}}, Waves{{{a}, {heart}}}, Waves{{{a}, {}}}, Waves{{{a}}, false}}) {
    error.clear();
    CHECK(!MakeWaves(document, wrong, {}, height, error, 3) && !error.empty() && document.All().size() == before);
  }
  CHECK(MakeWaves(document, {{{a}, {b}}, true, Then::Appear, {heart}}, {}, height, error, 4));
  for (const Key key : {a, b, heart})
    CHECK(Setting(*document.Find(key), "hide") == -1);
  CHECK(Setting(*document.Find(a), "creic", 5) == 0);

  Race race;
  race.rings = 3;
  const auto made = MakeRace(document, race, {}, error, 5);
  CHECK(made && made->size() == 5); // the start, the rings and the helper with the links
  CHECK(CountEvents(document, "jcntdwn.") == 2);
  CHECK(MakeRace(document, race, {30, 0, 0}, error, 6) && std::count_if(document.All().begin(), document.All().end(), [](const Entry& one) { return OwnModel::IsPart(*one.node); }) == 1);
  race.pickups = {a};
  CHECK(!MakeRace(document, race, {}, error, 7));
  race.pickups = {AddThing(document, kShard, {}), AddThing(document, kShard, {})};
  const auto collected = MakeRace(document, race, {}, error, 8);
  CHECK(collected && collected->size() == 2);
}

static void TestWalked() {
  const auto steps = ReadWalked("l data\\a.atr\ng 1 2 3\na 1 3 3\nd 1 0 3\nl DATA\\A.atr\ng 0 0 0\nl data\\b.atr\ng 9 9 9\nbroken\n", "data\\a.atr");
  CHECK(steps.size() == 4);
  if (steps.size() != 4)
    return;
  CHECK(steps[0].isFirst && !steps[1].isFirst && !steps[2].isFirst && steps[3].isFirst);
  CHECK(steps[1].kind == WalkedStep::Kind::Air && steps[2].kind == WalkedStep::Kind::Death && Near(steps[0].place, {1, 2, 3}));
}

static void TestPortals() {
  LevelDocument document;
  const std::string there = "data\\levels\\custom\\b\\b.atr";
  AddPortal(document, there, "gate", {}, 0, [](const std::string&) { return 0.0f; }, 1);
  CHECK(LevelsBehind(document) == std::vector<std::string>{there});
  AddStartPoint(document, "gate", {}, 90, 2);
  CHECK(StartPointsOf(document) == std::vector<std::string>{"gate"});
  // Each world has saved values of its own.
  CHECK(LeavesWorld("data\\levels\\custom\\a\\a.atr", there) && LeavesWorld("data\\levels\\hub\\hub.atr", there) && LeavesWorld(there, "data\\levels\\hub\\hub.atr"));
  CHECK(!LeavesWorld(there, there) && !LeavesWorld("data\\levels\\hub\\hub.atr", "data\\levels\\c\\c.atr"));
}

// A level that is made like that of the first Sumo, with something that does not belong to him
static LevelDocument MakeArenaLevel(const Arena& arena) {
  LevelDocument out;
  const auto link = [&](Key from, Key to) {
    out.Change({from}, [&](TextNode& node) { AddLink(node, LinkPart(CausePart("Setup"), {EventPart("Turn on", IdOf(*out.Find(to)))})); }, "");
  };
  const Key boss = AddThing(out, arena.boss, {100, arena.floor + 1, 50}, "SUMO"), ring = AddThing(out, kCylinder, {100, arena.floor + 8, 50}, arena.ring);
  const Key deity = AddThing(out, kDeity, {}), score = AddThing(out, "data\\actors\\widgets\\widget.atr", {-10, 5, 0}, "score");
  const Key screen = AddThing(out, "data\\actors\\widgets\\screenproxy.atr", {-20, 1, 0}, "screenproxy");
  AddThing(out, kHelper, {90, arena.floor, 50}, "vexxbossstart"); // no link leads to it
  const Key other = AddThing(out, kEnemy, {}, "other");
  link(ring, boss);
  link(boss, score);
  link(boss, deity);
  link(other, deity); // which must not bring it along
  (void)screen;
  return out;
}

static void TestArenas() {
  const Arena& arena = Arenas().front();
  const LevelDocument from = MakeArenaLevel(arena);
  std::string error;
  for (const bool hasPlatform : {true, false}) {
    LevelDocument document;
    for (int i = 0; i < 9; ++i) // so that no number is the same as there
      AddThing(document, kPlatform, {});
    CHECK(!HasArena(document, arena) && ArenaIn(document, arena).empty());
    const auto made = AddArena(document, from, arena, {{10, 20, 30}, hasPlatform}, error, 1);
    const float floor = hasPlatform ? 22.0f : 20.0f;
    CHECK(made.size() == (hasPlatform ? 6u : 5u) && HasArena(document, arena) && !FindType(document, kEnemy));
    const long long boss = IdOf(*document.Find(made.front()));
    CHECK(Near(VectorOf(*document.Find(made.front()), "pos"), {10, floor + 1, 30}));
    const auto deity = FindType(document, kDeity);
    CHECK(deity.has_value());
    for (const Entry& entry : document.All()) {
      const std::string name = NameOf(*entry.node);
      if (name == "score")
        CHECK(Near(VectorOf(*entry.node, "pos"), {-10, 5, 0})); // a place on the screen
      if (name == "vexxbossstart")
        CHECK(Near(VectorOf(*entry.node, "pos"), {0, floor, 30}));
      if (name == arena.ring)
        CHECK(EventsOf(document, entry.key).front().target == boss && EventsOf(document, entry.key).size() == (hasPlatform ? 1u : 2u));
      for (const Event& event : EventsOf(document, entry.key))
        CHECK(document.FindId(event.target).has_value());
    }
    CHECK(ArenaIn(document, arena).size() == (hasPlatform ? 4u : 3u) && ArenaIn(document, arena, true).size() == (hasPlatform ? 5u : 4u));
    document.Undo();
    CHECK(!HasArena(document, arena) && document.All().size() == 9);
  }
  LevelDocument document;
  CHECK(AddArena(document, LevelDocument{}, arena, {}, error, 1).empty() && !error.empty());
}

int main() {
  TestPaths();
  TestZones();
  TestPuzzles();
  TestChallenges();
  TestWalked();
  TestPortals();
  TestArenas();
  if (failures == 0)
    std::puts("OK");
  return failures != 0;
}
