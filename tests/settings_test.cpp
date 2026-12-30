// Tests of the port's own settings, of the page that changes them, and of what the port adds to the game's menus.
#include "menu/port_entries.hpp"
#include "menu/settings.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static LinkEvent Event(EventKind kind, std::uint32_t id, std::vector<LinkParameters::Value> values = {}) {
  LinkEvent event;
  event.kind = kind;
  event.id = id;
  event.parameters.values = std::move(values);
  return event;
}

static Link ButtonLink(std::uint32_t buttons, std::vector<LinkEvent> events) {
  Link link;
  link.cause.kind = CauseKind::ControllerButton;
  link.cause.parameters.values = {{"any", "", static_cast<double>(buttons)}};
  link.events = std::move(events);
  return link;
}

static LinkedLevel::Object& Add(LinkedLevel& level, std::uint32_t id, std::vector<Link> links) {
  LinkedLevel::Object& object = level.objects.emplace_back();
  object.id = id;
  object.type = std::make_shared<LinkedLevel::Type>();
  object.widget = TextPart{"actor_variables", "", {}, {}};
  object.links = LinkSet(std::move(links));
  return object;
}

static const LinkedLevel::Object* Find(const LinkedLevel& level, std::uint32_t id) {
  for (const auto& object : level.objects)
    if (object.id == id)
      return &object;
  return nullptr;
}

static void TestSettings() {
  CHECK(Settings::Parse("") == Settings{});
  Settings changed;
  changed.language = 4;
  changed.graphics.shape = 4;
  changed.graphics.isFullscreen = true;
  CHECK(Settings::Parse(changed.Write()) == changed);
  CHECK(Settings::Parse("wide 0").graphics.shape == 1); // of an older version
  CHECK(Settings::Parse("wide 1").graphics.shape == 0);
  CHECK(Settings::Parse("language 99\nwide\nsomething 3\nfullscreen 1").graphics.isFullscreen);
  CHECK(Settings::Parse("language 99").language == 0);
}

static void TestOptions() {
  using namespace MenuButton;
  LinkedLevel level;
  Add(level, 61, {ButtonLink(kStart, {Event(EventKind::Focus, 41), Event(EventKind::PlaySound, 61)}), ButtonLink(kDown, {Event(EventKind::Focus, 61, {{"a", "", 3}})})});
  Add(level, 48, {});
  Link names;
  names.cause.kind = CauseKind::Name;
  names.events = {Event(EventKind::Name, 48), Event(EventKind::Name, 61)};
  Add(level, 69, {names});
  AddPortEntries(kOptionsMenu, 2, "", level);
  const auto* const language = Find(level, 1001);
  CHECK(language && Find(level, 1002));
  if (!language)
    return;
  const Link& open = language->links.All()[0];
  CHECK(open.events.size() == 2 && open.events[0].kind == EventKind::PlaySound && open.events[0].id == 1001);
  CHECK(open.events[1].kind == EventKind::Level && open.events[1].parameters.Text("ln") == kLanguageMenu);
  CHECK(language->links.All()[1].events[0].id == 1001);
  CHECK(Find(level, 69)->links.All()[0].events.size() == 2); // only the new one is told
  CHECK(!Find(level, 61) && !Find(level, 48)); // "Default" is gone
}

// The prototype for the PlayStation 2 has other numbers, and each entry names the next one.
static void TestOptionsOfPrototype() {
  using namespace MenuButton;
  LinkedLevel level;
  const auto add = [&](std::uint32_t id, const char* picture, std::uint32_t above, std::uint32_t below, float height) {
    std::vector<Link> links;
    if (above != 0)
      links = {ButtonLink(kDown | kStickDown, {Event(EventKind::Focus, below, {{"a", "", 0}})}), ButtonLink(kUp | kStickUp, {Event(EventKind::Focus, above, {{"a", "", 0}})}),
               ButtonLink(kStart | kA, {Event(EventKind::Focus, 40), Event(EventKind::Level, id, {{"do", "", 5}, {"ln", "SaveOptions.atr", 0}})})};
    auto& object = Add(level, id, std::move(links));
    object.widget->parts.push_back({"w_bm", std::string("$/Data/Textures\\FrontEnd\\") + picture, {}, {}});
    object.position[1] = height;
  };
  add(11, "Opt_SaveOptions-Dark.tga", 50, 52, -9.67f);
  add(12, "Opt_SaveOptions-Light.tga", 0, 0, -9.67f);
  add(37, "Opt_Default-Light.tga", 0, 0, 0.75f);
  add(38, "Opt_Rumble-Light.tga", 0, 0, 7.62f);
  add(39, "Opt_Volume-Light.tga", 0, 0, 14.45f);
  add(50, "Opt_Default-Dark.tga", 51, 11, 0.75f);
  add(51, "Opt_Rumble-Dark.tga", 52, 50, 7.62f);
  add(52, "Opt_Volume-Dark.tga", 11, 51, 14.54f);
  add(61, "Slider.tga", 0, 0, 0); // has the number that "Default" has in the finished game
  AddPortEntries(kOptionsMenu, 2, "", level, true, true);
  CHECK(!Find(level, 50) && !Find(level, 37) && Find(level, 61));
  // Down through all entries, back to the first one, and up again
  const auto next = [&](std::uint32_t id, std::size_t link) { return Find(level, id) ? Find(level, id)->links.All()[link].events[0].id : 0; };
  std::vector<std::uint32_t> way{52};
  for (int i = 0; i < 6; ++i)
    way.push_back(next(way.back(), 0));
  CHECK(way[1] == 51 && way[2] == 1001 && way[4] == 1101 && way[5] == 11 && way[6] == 52);
  for (std::size_t i = 1; i < way.size(); ++i) {
    CHECK(next(way[i], 1) == way[i - 1]);
    CHECK(i == 6 || (Find(level, way[i]) && Find(level, way[i])->position[1] < Find(level, way[i - 1])->position[1] - 5)); // none lies on another
  }
}

static void TestLanguages() {
  LinkedLevel level;
  Add(level, 19, {ButtonLink(MenuButton::kStart, {Event(EventKind::Name, 22)})});
  Add(level, 3, {}).widget->parts.push_back({"w_sp", "", {4}, {}}); // as on the prototype: cannot be chosen
  Link setup;
  setup.cause.kind = CauseKind::Setup;
  setup.events = {Event(EventKind::Focus, 19), Event(EventKind::Name, 19), Event(EventKind::Level, 22, {{"do", "", 128}, {"ln", "somewhere", 0}})};
  Add(level, 22, {setup});
  AddPortEntries("data/levels/frontend/memorycard/languageselect/languageselect.atr", 4, "next.atr", level);
  const auto& events = Find(level, 22)->links.All()[0].events;
  CHECK(events[0].id == 3 && events[1].id == 19); // German has the focus
  CHECK(Find(level, 3)->widget->Find("w_sp")->Number() == 5);
  CHECK(events[2].parameters.Text("ln") == "next.atr" && events[2].parameters.Integer("do") == 1);
  const auto& english = Find(level, 19)->links.All()[0].events;
  CHECK(english.size() == 2 && english[0].kind == EventKind::Language && english[0].parameters.Integer("l") == 2);
}

static void TestMainMenu() {
  Link american = ButtonLink(MenuButton::kDown, {Event(EventKind::Focus, 8, {{"a", "", 3}, {"f", "", 0}})});
  Link european = ButtonLink(MenuButton::kDown, {Event(EventKind::Focus, 9, {{"a", "", 0}})});
  LinkCondition console;
  console.kind = ConditionKind::Language;
  american.conditions = european.conditions = {console};
  LinkedLevel level;
  Add(level, 1, {});
  Add(level, 2, {});
  Add(level, 8, {american, european});
  AddPortEntries(kMainMenu, 2, "", level);
  const auto& links = Find(level, 8)->links.All();
  CHECK(level.objects.size() == 1);
  CHECK(links.size() == 1 && links[0].conditions.empty() && links[0].events[0].parameters.Integer("f") == 2);
}

static void TestMods() {
  LinkedLevel level;
  Add(level, 1, {});
  Add(level, 2, {ButtonLink(MenuButton::kStart, {Event(EventKind::PlaySound, 2), Event(EventKind::Level, 2, {{"do", "", 1}, {"ln", "extras.atr", 0}, {"f", "", 8704}}),
                                                 Event(EventKind::Unhide, 2)})});
  Add(level, 8, {ButtonLink(MenuButton::kDown, {Event(EventKind::Focus, 8, {{"a", "", 3}, {"f", "", 0}})})});
  Add(level, 13, {ButtonLink(MenuButton::kUp, {Event(EventKind::Remove, 1), Event(EventKind::Remove, 2), Event(EventKind::Remove, 5)})});
  AddPortEntries(kMainMenu, 2, "", level, true);
  CHECK(level.objects.size() == 4);
  const auto& events = Find(level, 2)->links.All()[0].events;
  CHECK(events.size() == 2 && events[0].kind == EventKind::PlaySound);
  CHECK(events[1].parameters.Text("ln") == kModsPage && events[1].parameters.Integer("do") == 0x10 && events[1].parameters.Integer("f") == 2);
  CHECK(Find(level, 8)->links.All()[0].events[0].parameters.Integer("f") == 0); // it is not the last one now
  CHECK(Find(level, 13)->links.All()[0].events.size() == 1);

  LinkedLevel other; // a menu that is not as expected
  Add(other, 1, {});
  Add(other, 2, {});
  AddPortEntries(kMainMenu, 2, "", other, true);
  CHECK(other.objects.empty());
}

// The main menu of the prototype has "Free Strategy Guide" below, and each entry names the next one.
static void TestWorldsOfPrototype() {
  using namespace MenuButton;
  LinkedLevel level;
  const auto add = [&](std::uint32_t id, const char* picture, std::uint32_t above, std::uint32_t below, float height) {
    auto& object = Add(level, id, {ButtonLink(kDown, {Event(EventKind::Focus, below, {{"a", "", 0}})}), ButtonLink(kUp, {Event(EventKind::Focus, above, {{"a", "", 0}})}),
                                   ButtonLink(kStart, {Event(EventKind::Level, id, {{"do", "", 1}, {"ln", "extras.atr", 0}})})});
    object.widget->parts.push_back({"w_bm", std::string("$/Data/Textures\\FrontEnd\\") + picture, {}, {}});
    object.position[1] = height;
  };
  add(11, "Opt_LoadGame-Night.tga", 3, 12, 14.97f);
  add(12, "Opt_NewGame-Dark.tga", 11, 10, 7.7f);
  add(10, "Options-Dark.tga", 12, 4, 1.1f);
  add(4, "Opt_Extras-Dark.tga", 10, 3, -4.7f);
  add(2, "Opt_Extras-Light.tga", 10, 3, -4.7f);
  add(3, "Opt_FREE-Dark.tga", 4, 11, -11.86f);
  AddPortEntries(kMainMenu, 2, "", level, true, false, true);
  const std::uint32_t way[] = {11, 12, 10, 1201, 4, 3};
  for (std::size_t i = 0; i < std::size(way); ++i) {
    const auto *const object = Find(level, way[i]), *const next = Find(level, way[(i + 1) % std::size(way)]);
    CHECK(object && next);
    if (!object || !next)
      return;
    CHECK(object->links.All()[0].events[0].id == next->id && next->links.All()[1].events[0].id == object->id);
    CHECK(i + 1 == std::size(way) || next->position[1] < object->position[1] - 5); // none lies on another
  }
}

static void TestWorlds() {
  LinkedLevel level;
  Add(level, 1, {}).position[1] = -5.5f;
  Add(level, 2, {ButtonLink(MenuButton::kStart, {Event(EventKind::PlaySound, 2), Event(EventKind::Level, 2, {{"do", "", 1}, {"ln", "extras.atr", 0}})})});
  Add(level, 8, {ButtonLink(MenuButton::kDown, {Event(EventKind::Focus, 8, {{"a", "", 3}, {"f", "", 0}})})});
  Add(level, 9, {ButtonLink(MenuButton::kStart, {Event(EventKind::Unhide, 2), Event(EventKind::Focus, 2)})});
  AddPortEntries(kMainMenu, 2, "", level, true, false, true);
  const auto *const worlds = Find(level, 1201), *const mods = Find(level, 2);
  CHECK(level.objects.size() == 6 && worlds && mods && Find(level, 1202));
  if (!worlds || !mods)
    return;
  CHECK(worlds->position[1] > mods->position[1] + 5);
  const auto& events = worlds->links.All()[0].events;
  CHECK(events[0].id == 1201 && events[1].parameters.Text("ln") == kWorldsPage && mods->links.All()[0].events[1].parameters.Text("ln") == kModsPage);
  CHECK(worlds->widget->Find("w_bm")->text == std::string(kWorldsPage) + "-dark.tga" && mods->widget->Find("w_bm")->text == std::string(kModsPage) + "-dark.tga");
  const auto& told = Find(level, 9)->links.All()[0].events; // both appear, but only one has the focus
  CHECK(told.size() == 3 && told[2].kind == EventKind::Unhide && told[2].id == 1201);
}

int main() {
  TestSettings();
  TestOptions();
  TestOptionsOfPrototype();
  TestLanguages();
  TestMainMenu();
  TestMods();
  TestWorlds();
  TestWorldsOfPrototype();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
