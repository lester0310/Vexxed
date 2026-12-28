// Tests of what menus need of the links: buttons, focus, groups, saved values and the memory card.
#include "game/level_links.hpp"
#include "link_builder.hpp"

#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr std::uint32_t kA = 0x40, kB = 0x80;

struct Log : LevelLinks::Output {
  std::map<std::size_t, int> sounds;
  std::vector<std::string> movies;
  std::vector<bool> moviePauses;
  std::vector<int> soundModes;
  int cards = 0;
  std::size_t below = LevelLinks::kNone; // what FindFocus finds
  void PlaySound(std::size_t object, const LinkEvent&) override { ++sounds[object]; }
  void PlayMovie(std::size_t, const std::string& name, float) override { movies.push_back(name); }
  void PauseMovie(bool paused) override { moviePauses.push_back(paused); }
  void SetSoundMode(int mode) override { soundModes.push_back(mode); }
  void UseMemoryCard(std::size_t, const LinkEvent&) override { ++cards; }
  std::size_t FindFocus(std::size_t, LevelLinks::FocusWay, float, bool) override { return below; }
};

struct Menu {
  LinkedLevel level;
  Log log;
  std::unique_ptr<LevelLinks> links;
  LevelLinks::SavedValues first;

  Menu() { level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>(); }
  LinkedLevel::Object& Add(Parts own) {
    LinkedLevel::Object& object = level.objects.emplace_back();
    object.type = std::make_shared<LinkedLevel::Type>();
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.links = ReadLinks(Group("actor", std::move(own)));
    return object;
  }
  void Step(std::uint32_t pressed = 0) {
    if (!links) {
      links = std::make_unique<LevelLinks>(level);
      links->SetFirstValues(&first);
    }
    links->SetButtons({pressed, 0, pressed});
    links->Update(1 / 60.0f, nullptr, 0.5f, log);
  }
};

static TextPart To(const std::string& name, int id, Parts more = {}) {
  more.push_back(Value("targetid", id));
  return Event(name, std::move(more));
}
static TextPart Pressed(std::uint32_t buttons) { return Cause("CoBu", {Value("agc", buttons)}); }

static void TestButtonsAndFocus() {
  Menu menu;
  menu.Add({LinkOf(Cause("Setup"), {To("Controller", 1, {Value("tact", 1)}), To("Focus.", 1)}), LinkOf(Pressed(kA), {To("Play sound", 1)}),
            LinkOf(Pressed(kB), {To("Focus.", 1, {Value("a", 3)})})});
  menu.Add({LinkOf(Pressed(kA), {To("Play sound", 2)}), LinkOf(Pressed(kB), {To("Focus.", 2, {Value("a", 3)})})});
  menu.Add({LinkOf(Pressed(kA), {To("Play sound", 3)})});
  menu.Step();
  CHECK(menu.links->Focus() == 1);
  menu.Step(kA);
  CHECK(menu.log.sounds[1] == 1 && menu.log.sounds[2] == 0); // only the one that has the focus listens
  menu.Step(kB);
  CHECK(menu.links->Focus() == 1); // there is none below
  menu.log.below = 2;
  menu.Step(kB);
  CHECK(menu.links->Focus() == 2); // one press goes one step
  menu.Step(kA);
  CHECK(menu.log.sounds[1] == 1 && menu.log.sounds[2] == 1 && menu.log.sounds[3] == 0); // the controller went along
}

// The chest in the Leviathan: Vexx uses it, and three buttons one after the other open it.
static void TestLock() {
  Menu menu;
  const auto key = [](std::uint32_t button, const std::string& name) { return LinkOf(Pressed(button), {To("KeySeq.", 1, {Value("a", 1), Words("s", name)})}); };
  LinkedLevel::Object& chest = menu.Add({LinkOf(Cause("PlUse"), {To("Controller", 1, {Value("tact", 1)})}), key(kA, "A"), key(kB, "B"),
                                         LinkOf(Cause("KeySeq", {Value("c", 1)}), {To("Play sound", 1)})});
  chest.isUsable = true;
  chest.lock.Apply(Group("actor_variables", {Value("a_ksk", 1), Words("a_ks", "A B A")}));
  chest.position = {0, 0, 5};
  menu.Step(kA);
  CHECK(!menu.links->Use({0, 0, 0}, {0, 0, 1}, menu.log));  // too far away
  CHECK(!menu.links->Use({0, 0, 3}, {0, 0, -1}, menu.log)); // behind him
  CHECK(menu.links->Use({0, 0, 3}, {0, 0, 1}, menu.log));
  for (const std::uint32_t button : {kB, kA, kB})
    menu.Step(button);
  CHECK(menu.log.sounds[1] == 0);
  menu.Step(kA);
  CHECK(menu.log.sounds[1] == 1); // the last three count
  menu.Step(kA);
  CHECK(menu.log.sounds[1] == 1);
}

static void TestGroups() {
  Menu menu;
  menu.Add({LinkOf(Cause("Setup"), {To("Group.", 1, {Value("a", 32), Value("g", 20)}), To("Group.", 1, {Value("a", 2), Value("g", 30)})}),
            LinkOf(Cause("Name", {Words("name", "show")}), {To("Group.", 1, {Value("a", 16), Value("g", 20)}),
                                                            To("Group.", 1, {Value("a", 1), Words("g", "30")})})});
  menu.Add({}).group = 20;
  menu.Add({}).group = 30;
  menu.Add({}).group = 10;
  menu.Step();
  CHECK(!menu.links->Get(2).IsDrawn() && menu.links->Get(2).isUpdated);
  CHECK(!menu.links->Get(3).IsDrawn() && !menu.links->Get(3).isUpdated);
  CHECK(menu.links->Get(4).IsDrawn() && menu.links->Get(1).IsDrawn());
  LinkTrigger show;
  show.kind = CauseKind::Name;
  show.name = "show";
  menu.links->TellAll(show, menu.log);
  CHECK(menu.links->Get(2).IsDrawn() && menu.links->Get(3).IsDrawn() && menu.links->Get(3).isUpdated);
}

static void TestPages() {
  Menu menu;
  const auto page = [](int number, const std::string& name) {
    return LinkOf(Cause("Name", {Words("name", name)}), {To("jscase", 1, {Value("sc", number), Value("a", 20), Value("b", 30)})});
  };
  menu.Add({page(10, "hide"), page(11, "show")});
  menu.Add({}).position = {0, 0, 24};
  menu.Add({}).position = {0, 0, 5};
  menu.Step();
  LinkTrigger name;
  name.kind = CauseKind::Name;
  name.name = "hide";
  menu.links->TellAll(name, menu.log);
  CHECK(!menu.links->Get(2).IsActive() && menu.links->Get(3).IsActive());
  name.name = "show";
  menu.links->TellAll(name, menu.log);
  CHECK(menu.links->Get(2).IsActive());
}

static void TestMemoryCard() {
  Menu menu;
  const auto answer = [](int actions, int results) { return Cause("MemU", {Value("c", actions), Value("s", results)}); };
  menu.Add({LinkOf(Cause("Setup"), {To("MemU.", 1)}), LinkOf(answer(8, 4), {To("Play sound", 1)}), LinkOf(answer(8, 128), {To("Play sound", 2)}),
            LinkOf(answer(2, 4), {To("Play sound", 3)}), LinkOf(answer(8, 0), {To("Play sound", 4)})});
  for (int i = 0; i < 3; ++i)
    menu.Add({});
  menu.Step();
  CHECK(menu.log.cards == 1);
  LinkTrigger worked;
  worked.kind = CauseKind::MemoryUnit;
  worked.bits = 8;
  worked.value = 4;
  menu.links->TellAll(worked, menu.log);
  CHECK(menu.log.sounds[1] == 1 && menu.log.sounds[2] == 0 && menu.log.sounds[3] == 0 && menu.log.sounds[4] == 1);
}

static void TestNewGame() {
  Menu menu;
  const std::string file = "data\\history\\game.hst";
  menu.first = {{{file, 1}, 4}, {{file, 2}, 7}};
  menu.Add({LinkOf(Cause("Setup"), {Event("Hist", {Words("hstf", file), Value("itm", 1), Value("val", 9)}),
                                   Event("Hist", {Words("hstf", file), Value("itm", 3), Value("val", 9)})}),
            LinkOf(Cause("Name", {Words("name", "one")}), {Event("Hist", {Words("hstf", file), Value("itm", 1), Value("fnc", 2)})}),
            LinkOf(Cause("Name", {Words("name", "all")}), {Event("Hist", {Words("hstf", file), Value("fnc", 2)})})});
  menu.Step();
  CHECK(menu.links->Saved(file, 1) == 9 && menu.links->Saved(file, 3) == 9);
  LinkTrigger name;
  name.kind = CauseKind::Name;
  name.name = "one";
  menu.links->TellAll(name, menu.log);
  CHECK(menu.links->Saved(file, 1) == 4 && menu.links->Saved(file, 3) == 9);
  name.name = "all";
  menu.links->TellAll(name, menu.log);
  CHECK(menu.links->Saved(file, 1) == 4 && menu.links->Saved(file, 2) == 7 && menu.links->Saved(file, 3) == 0);
}

// The airship flies three times as fast while the button is held, but only with the controller.
static void TestAirship() {
  for (const bool hasController : {false, true}) {
    Menu menu;
    LinkedLevel::Object& ship = menu.Add({LinkOf(Cause("Setup"), {To("Controller", 1, {Value("tact", hasController ? 1 : 2)})})});
    auto type = std::make_shared<LinkedLevel::Type>(*ship.type);
    type->code = "WindShip";
    ship.type = type;
    ship.pathId = 9;
    std::vector<LevelPath::Point> points(2);
    points[1].position = {100, 0, 0};
    points[0].duration = points[1].duration = 100;
    menu.level.paths.push_back(LevelPath("", 9, LevelPath::Type::Once, true, false, points));
    menu.Step();
    const float start = menu.links->Get(1).position[0];
    menu.Step();
    const float middle = menu.links->Get(1).position[0];
    menu.Step(0x80);
    const float ratio = (menu.links->Get(1).position[0] - middle) / (middle - start);
    CHECK(std::fabs(ratio - (hasController ? 3 : 1)) < 0.2f);
  }
}

static void TestVideoStream() {
  Menu menu;
  menu.Add({LinkOf(Cause("Setup"), {To("VidStr.", 1, {Value("a", 0), Words("vn", "$/Data\\Videos\\Cine1-ep.thp")}),
                                    To("VidStr.", 1, {Value("a", 2)}), To("VidStr.", 1, {Value("a", 0), Words("vn", "")}),
                                    To("VidStr.", 1, {Value("a", 1)})}),
            LinkOf(Cause("VidStr", {Words("vn", "$/Data\\Videos\\Cine1-ep.wmv")}), {To("Play sound", 1)}),
            LinkOf(Cause("VidStr", {Words("vn", "$/Data\\Videos\\Cine2-ep.thp")}), {To("Play sound", 2)}),
            LinkOf(Cause("VidStr"), {To("Play sound", 3)})});
  menu.Add({});
  menu.Add({});
  menu.Step();
  CHECK((menu.log.movies == std::vector<std::string>{"data\\videos\\cine1-ep.thp", ""}));
  CHECK((menu.log.moviePauses == std::vector<bool>{true, false}));
  LinkTrigger ended;
  ended.kind = CauseKind::VideoStream;
  ended.name = "data\\videos\\cine1-ep.thp";
  menu.links->TellAll(ended, menu.log);
  CHECK(menu.log.sounds[1] == 1 && menu.log.sounds[2] == 0 && menu.log.sounds[3] == 1);
}

static void TestFocusTargetsAndSoundMode() {
  Menu menu;
  menu.Add({LinkOf(Cause("Setup"), {To("Focus.", 1), To("Focus.", 2), Event("Play sound", {Value("es", 18)}), Event("Play sound", {Value("es", 19)}),
                                    Event("SndMode", {Value("m", 0)}), Event("SndMode", {Value("m", 1)})})});
  menu.Add({});
  menu.Step();
  CHECK(menu.log.sounds[2] == 1 && menu.log.sounds[1] == 1);
  CHECK((menu.log.soundModes == std::vector<int>{0, 1}));
}

int main() {
  TestAirship();
  TestButtonsAndFocus();
  TestGroups();
  TestLock();
  TestPages();
  TestMemoryCard();
  TestNewGame();
  TestVideoStream();
  TestFocusTargetsAndSoundMode();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
