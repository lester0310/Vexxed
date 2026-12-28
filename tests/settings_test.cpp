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
  Add(level, 61, {ButtonLink(kStart, {Event(EventKind::Focus, 41), Event(EventKind::PlaySound, 61)}), ButtonLink(kDown, {Event(EventKind::Focus, 61)})});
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
  CHECK(language->position[1] > Find(level, 61)->position[1]);
  const Link& open = language->links.All()[0];
  CHECK(open.events.size() == 2 && open.events[0].kind == EventKind::PlaySound && open.events[0].id == 1001);
  CHECK(open.events[1].kind == EventKind::Level && open.events[1].parameters.Text("ln") == kLanguageMenu);
  CHECK(language->links.All()[1].events[0].id == 1001);
  CHECK(Find(level, 69)->links.All()[0].events.size() == 4);
  CHECK(Find(level, 61)->links.All()[0].events[0].id == 41); // this one stays as it was
}

static void TestLanguages() {
  LinkedLevel level;
  Add(level, 19, {ButtonLink(MenuButton::kStart, {Event(EventKind::Name, 22)})});
  Link setup;
  setup.cause.kind = CauseKind::Setup;
  setup.events = {Event(EventKind::Focus, 19), Event(EventKind::Name, 19), Event(EventKind::Level, 22, {{"do", "", 128}, {"ln", "somewhere", 0}})};
  Add(level, 22, {setup});
  AddPortEntries("data/levels/frontend/memorycard/languageselect/languageselect.atr", 4, "next.atr", level);
  const auto& events = Find(level, 22)->links.All()[0].events;
  CHECK(events[0].id == 3 && events[1].id == 19); // German has the focus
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

int main() {
  TestSettings();
  TestOptions();
  TestLanguages();
  TestMainMenu();
  TestMods();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
