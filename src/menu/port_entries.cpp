#include "port_entries.hpp"

#include "files/tree_archive.hpp"
#include "menu/disc_page.hpp"
#include "menu/graphics_entry.hpp"
#include "menu/graphics_page.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace vexxed {
namespace {

using Object = LinkedLevel::Object;

Object* Find(LinkedLevel& level, std::uint32_t id) {
  const auto found = std::find_if(level.objects.begin(), level.objects.end(), [&](const Object& object) { return object.id == id; });
  return found == level.objects.end() ? nullptr : &*found;
}

void Set(LinkParameters& parameters, const std::string& name, const std::string& text, double number) {
  const auto found = std::find_if(parameters.values.begin(), parameters.values.end(), [&](const auto& value) { return value.name == name; });
  if (found != parameters.values.end())
    *found = {name, text, number};
  else
    parameters.values.push_back({name, text, number});
}

void SetWidget(Object& object, const std::string& name, const std::string& text, double number) {
  if (!object.widget)
    return;
  auto& parts = object.widget->parts;
  std::erase_if(parts, [&](const TextPart& part) { return part.name == name; });
  parts.push_back({name, text, text.empty() ? std::vector<double>{number} : std::vector<double>{}, {}});
}

// Calls `change` with each link of an object of its own.
template <typename Change> void ChangeLinks(Object& object, Change&& change) {
  std::vector<Link> links = object.links.All();
  for (Link& link : links)
    change(link);
  object.links = LinkSet(std::move(links));
}

bool IsSelect(const Link& link) {
  return link.cause.kind == CauseKind::ControllerButton && (link.cause.parameters.Bits("any") & MenuButton::kStart) != 0;
}

// Another entry like "Default": the entry itself, and the bright picture over it that beats while it has the focus
struct Entry {
  std::uint32_t id, brightId;
  float height;       // where it is, in the units of the menu
  std::string menu;   // that it opens
  std::string picture; // with "-Dark.tga" and "-Light.tga"; "port\\...": a made word
  int how = 1;         // "do" of the event "Level": 0x10 opens it on top
};

constexpr std::uint32_t kDefault = 61, kDefaultBright = 48, kManager = 69; // objects of the options

void AddEntry(LinkedLevel& level, const Entry& entry) {
  const Object* const example = Find(level, kDefault);
  const Object* const exampleBright = Find(level, kDefaultBright);
  if (!example || !exampleBright)
    return;
  const auto rename = [&](std::uint32_t& id) { id = id == kDefault ? entry.id : id == kDefaultBright ? entry.brightId : id; };
  const auto make = [&](Object object, bool isBright) {
    rename(object.id);
    object.name = entry.menu;
    object.place[1][3] += entry.height - object.position[1];
    object.position[1] = entry.height;
    const std::string picture = entry.picture.starts_with("port\\") ? entry.picture + (isBright ? "-light.tga" : "-dark.tga")
                                                                   : "$/Data/Textures\\FrontEnd\\" + entry.picture + (isBright ? "-Light.tga" : "-Dark.tga");
    SetWidget(object, "w_bm", picture, 0);
    ChangeLinks(object, [&](Link& link) {
      for (LinkEvent& event : link.events)
        rename(event.id);
      if (!IsSelect(link))
        return;
      std::erase_if(link.events, [](const LinkEvent& event) { return event.kind != EventKind::PlaySound; });
      LinkEvent open;
      open.kind = EventKind::Level;
      open.name = "Level";
      open.id = entry.id;
      Set(open.parameters, "do", "", entry.how);
      Set(open.parameters, "ln", entry.menu, 0);
      Set(open.parameters, "f", "", 2); // the picture behind the menu goes on
      link.events.push_back(std::move(open));
    });
    return object;
  };
  Object normal = make(*example, false), bright = make(*exampleBright, true);
  level.objects.push_back(std::move(normal));
  level.objects.push_back(std::move(bright));
  // The manager tells all entries by name to come and go.
  if (Object* const manager = Find(level, kManager))
    ChangeLinks(*manager, [&](Link& link) {
      const std::vector<LinkEvent> events = link.events;
      for (LinkEvent event : events)
        if (event.kind == EventKind::Name && (event.id == kDefault || event.id == kDefaultBright)) {
          rename(event.id);
          link.events.push_back(std::move(event));
        }
    });
}

void SetHeight(LinkedLevel& level, std::uint32_t id, float height) {
  if (Object* const object = Find(level, id)) {
    object->place[1][3] += height - object->position[1];
    object->position[1] = height;
  }
}

// "Default" only put three settings back, so it goes. The entries of the port are made of it first.
void RemoveDefault(LinkedLevel& level) {
  const auto isDefault = [](std::uint32_t id) { return id == kDefault || id == kDefaultBright; };
  std::erase_if(level.objects, [&](const Object& object) { return isDefault(object.id); });
  for (Object& object : level.objects) // what was told to it
    ChangeLinks(object, [&](Link& link) { std::erase_if(link.events, [&](const LinkEvent& event) { return isDefault(event.id); }); });
}

// Sound, rumble, language, graphics and, if the disc can be changed, "Change Disc". "Save options" stays where it is, below them.
void ChangeOptions(LinkedLevel& level, bool hasDisc) {
  constexpr float kTop = 16.8f;
  const float step = hasDisc ? 5.75f : 7.4f; // closer together than in the original, for more of them
  for (const std::uint32_t id : {62u, 49u}) // rumble
    SetHeight(level, id, kTop - step);
  for (const std::uint32_t id : {kDefault, kDefaultBright})
    SetHeight(level, id, kTop - 4 * step);
  AddEntry(level, {1001, 1002, kTop - 2 * step, kLanguageMenu, "Opt_Language"});
  if (!AddGraphicsEntry(level, -step))
    std::fprintf(stderr, "WARNING: The options menu is not as expected, so the graphics settings are only in the pause menu\n");
  else if (hasDisc) // AddGraphicsEntry has taken the numbers after the highest one
    AddEntry(level, {1101, 1102, kTop - 4 * step, kDiscPage, kDiscPage, 0x10});
  RemoveDefault(level);
}

void ChangeLanguages(LinkedLevel& level, int language, const std::string& after) {
  constexpr std::uint32_t kEnglish = 19, kManagerOfFlags = 22;
  constexpr int kBritish = 2;
  constexpr std::pair<int, std::uint32_t> kEntries[] = {{3, 18}, {4, 3}, {6, 17}, {7, 16}}; // languages and their objects
  std::uint32_t now = kEnglish;
  for (const auto& [number, id] : kEntries)
    now = number == language ? id : now;
  if (Object* const english = Find(level, kEnglish))
    ChangeLinks(*english, [&](Link& link) { // the console began with it, so this entry only closes the menu
      if (!IsSelect(link))
        return;
      LinkEvent event;
      event.kind = EventKind::Language;
      event.name = "Language.";
      event.id = kManagerOfFlags;
      Set(event.parameters, "a", "", 1);
      Set(event.parameters, "l", "", kBritish);
      link.events.insert(link.events.begin(), std::move(event));
    });
  if (Object* const manager = Find(level, kManagerOfFlags))
    ChangeLinks(*manager, [&](Link& link) {
      for (LinkEvent& event : link.events) {
        if (event.id == kEnglish && (event.kind == EventKind::Focus || event.kind == EventKind::Controller))
          event.id = now;
        if (event.kind == EventKind::Level) {
          Set(event.parameters, "do", "", 1);
          Set(event.parameters, "ln", after, 0);
          Set(event.parameters, "f", "", 2);
        }
      }
    });
}

// Makes "Mods" of an entry that the disc has already. False, and nothing changes, if it is not as expected.
bool MakeModsEntry(LinkedLevel& level, std::uint32_t entry, std::uint32_t brightEntry, std::uint32_t neighbour) {
  Object *const normal = Find(level, entry), *const bright = Find(level, brightEntry);
  const auto opens = [](const LinkEvent& event) { return event.kind == EventKind::Level; };
  if (!normal || !bright || std::none_of(normal->links.All().begin(), normal->links.All().end(), [&](const Link& link) {
        return IsSelect(link) && std::any_of(link.events.begin(), link.events.end(), opens);
      }))
    return false;
  constexpr float kHeight = -5.5f; // as far from the others as they are from each other
  for (Object* const object : {normal, bright}) {
    if (const Object* const other = Find(level, neighbour)) // as large as that one
      for (std::size_t i = 0; i < 2; ++i)
        object->place[i][i] = other->place[i][i];
    object->place[1][3] += kHeight - object->position[1];
    object->position[1] = kHeight;
  }
  SetWidget(*normal, "w_bm", std::string(kModsPage) + "-dark.tga", 0);
  SetWidget(*bright, "w_bm", std::string(kModsPage) + "-light.tga", 0);
  ChangeLinks(*normal, [&](Link& link) {
    if (!IsSelect(link))
      return;
    std::erase_if(link.events, [&](const LinkEvent& event) { return !opens(event) && event.kind != EventKind::PlaySound; });
    for (LinkEvent& event : link.events)
      if (opens(event)) {
        Set(event.parameters, "do", "", 0x10); // on top
        Set(event.parameters, "ln", kModsPage, 0);
        Set(event.parameters, "f", "", 2); // the picture behind the menu goes on
      }
  });
  for (Object& object : level.objects) // the European disc removes it
    ChangeLinks(object, [&](Link& link) {
      std::erase_if(link.events, [&](const LinkEvent& event) { return event.kind == EventKind::Remove && (event.id == entry || event.id == brightEntry); });
    });
  return true;
}

void ChangeMainMenu(LinkedLevel& level, bool hasMods) {
  constexpr std::uint32_t kOptions = 8, kExtras = 2, kExtrasBright = 1;
  const bool isLast = !hasMods || !MakeModsEntry(level, kExtras, kExtrasBright, kOptions); // Options
  if (isLast)
    std::erase_if(level.objects, [](const Object& object) { return object.id == kExtras || object.id == kExtrasBright; });
  Object* const options = Find(level, kOptions);
  if (!options)
    return;
  std::vector<Link> links = options->links.All();
  const auto isForConsole = [](const Link& link) {
    return link.cause.kind == CauseKind::ControllerButton &&
           std::any_of(link.conditions.begin(), link.conditions.end(), [](const LinkCondition& one) { return one.kind == ConditionKind::Language; });
  };
  const auto isStep = [](const Link& link) { // to the next entry, not to a certain one
    constexpr int kDown = 3;
    return std::any_of(link.events.begin(), link.events.end(), [](const LinkEvent& event) {
      return event.kind == EventKind::Focus && event.parameters.Integer("a") == kDown;
    });
  };
  std::erase_if(links, [&](const Link& link) { return isForConsole(link) && !isStep(link); });
  for (Link& link : links) {
    if (!isForConsole(link))
      continue;
    link.conditions.clear();
    for (LinkEvent& event : link.events)
      if (event.kind == EventKind::Focus)
        Set(event.parameters, "f", "", isLast ? 2 : 0); // after the last one comes the first
  }
  options->links = LinkSet(std::move(links));
}

} // namespace

void AddPortEntries(const std::string& name, int language, const std::string& afterLanguage, LinkedLevel& level, bool hasMods, bool hasDisc) {
  if (SameFileName(name, kOptionsMenu))
    ChangeOptions(level, hasDisc);
  else if (SameFileName(name, kLanguageMenu))
    ChangeLanguages(level, language, afterLanguage.empty() ? kOptionsMenu : afterLanguage);
  else if (SameFileName(name, kPauseMenu))
    AddGraphicsHint(level, SettingsTitle(language));
  else if (SameFileName(name, kMainMenu))
    ChangeMainMenu(level, hasMods);
}

} // namespace vexxed
