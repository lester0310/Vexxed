#include "port_entries.hpp"

#include "files/tree_archive.hpp"
#include "menu/disc_page.hpp"
#include "menu/graphics_entry.hpp"
#include "menu/graphics_page.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

using Object = LinkedLevel::Object;

Object* Find(LinkedLevel& level, std::uint32_t id) {
  const auto found = std::find_if(level.objects.begin(), level.objects.end(), [&](const Object& object) { return object.id == id; });
  return found == level.objects.end() ? nullptr : &*found;
}

constexpr std::uint32_t kNoObject = ~0u;

// The number of the entry with this picture. The prototype for the PlayStation 2 numbers the objects of its menus in another way than the
// finished game, so `usual` only counts for an object without a picture. kNoObject: there is no such entry
std::uint32_t NumberOf(LinkedLevel& level, std::string_view picture, std::uint32_t usual) {
  for (const Object& object : level.objects)
    if (const TextPart* const own = PictureOf(object); own && own->text.size() >= picture.size() &&
                                                       SameName(std::string_view(own->text).substr(own->text.size() - picture.size()), picture))
      return object.id;
  const Object* const object = Find(level, usual);
  return object && !PictureOf(*object) ? usual : kNoObject;
}

// The same for the object that tells the others what to do. It has no picture, but a name.
std::uint32_t ManagerOf(const LinkedLevel& level, std::string_view name, std::uint32_t usual) {
  const auto found = std::find_if(level.objects.begin(), level.objects.end(), [&](const Object& object) { return SameName(object.name, name); });
  return found == level.objects.end() ? usual : found->id;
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

struct OptionsNumbers { // of the objects of the options; the usual ones are those of the finished game
  explicit OptionsNumbers(LinkedLevel& level)
      : sound(NumberOf(level, "\\Opt_Volume-Dark.tga", 63)), soundBright(NumberOf(level, "\\Opt_Volume-Light.tga", 50)),
        rumble(NumberOf(level, "\\Opt_Rumble-Dark.tga", 62)), rumbleBright(NumberOf(level, "\\Opt_Rumble-Light.tga", 49)),
        normal(NumberOf(level, "\\Opt_Default-Dark.tga", 61)), normalBright(NumberOf(level, "\\Opt_Default-Light.tga", 48)),
        save(NumberOf(level, "\\Opt_SaveOptions-Dark.tga", 22)), saveBright(NumberOf(level, "\\Opt_SaveOptions-Light.tga", 23)),
        manager(ManagerOf(level, "Deity", 69)) {}
  std::uint32_t sound, soundBright, rumble, rumbleBright, normal, normalBright, save, saveBright, manager; // normal: "Default"
};

void AddEntry(LinkedLevel& level, const OptionsNumbers& numbers, const Entry& entry) {
  const std::uint32_t kDefault = numbers.normal, kDefaultBright = numbers.normalBright;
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
  if (Object* const manager = Find(level, numbers.manager))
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
void RemoveDefault(LinkedLevel& level, const OptionsNumbers& numbers) {
  const auto isDefault = [&](std::uint32_t id) { return id == numbers.normal || id == numbers.normalBright; };
  std::erase_if(level.objects, [&](const Object& object) { return isDefault(object.id); });
  for (Object& object : level.objects) // what was told to it
    ChangeLinks(object, [&](Link& link) { std::erase_if(link.events, [&](const LinkEvent& event) { return isDefault(event.id); }); });
}

// In the finished game, an entry gives the focus to the next one above or below it, whichever that is. In the prototype each names the next
// one, so the new ones must be named. `entries`: from the top; after the last one comes the first.
void JoinEntries(LinkedLevel& level, const std::vector<std::uint32_t>& entries) {
  for (std::size_t i = 0; i < entries.size(); ++i)
    if (Object* const object = Find(level, entries[i]))
      ChangeLinks(*object, [&](Link& link) {
        const std::uint32_t buttons = link.cause.kind == CauseKind::ControllerButton ? link.cause.parameters.Bits("any") : 0;
        const bool isUp = (buttons & MenuButton::kUp) != 0, isDown = (buttons & MenuButton::kDown) != 0;
        if (isUp == isDown || IsSelect(link))
          return;
        for (LinkEvent& event : link.events)
          if (event.kind == EventKind::Focus && event.parameters.Integer("a") == 0)
            event.id = entries[(i + (isDown ? 1 : entries.size() - 1)) % entries.size()];
      });
}

// Sound, rumble, language, graphics and, if the disc can be changed, "Change Disc". "Save options" stays where it is, below them.
void ChangeOptions(LinkedLevel& level, bool hasDisc) {
  constexpr float kTop = 16.8f, kSave = -12.55f; // the prototype has them closer to the middle
  const OptionsNumbers numbers(level);
  const float step = hasDisc ? 5.75f : 7.4f; // closer together than in the original, for more of them
  for (const std::uint32_t id : {numbers.sound, numbers.soundBright})
    SetHeight(level, id, kTop);
  for (const std::uint32_t id : {numbers.save, numbers.saveBright})
    SetHeight(level, id, kSave);
  for (const std::uint32_t id : {numbers.rumble, numbers.rumbleBright})
    SetHeight(level, id, kTop - step);
  for (const std::uint32_t id : {numbers.normal, numbers.normalBright})
    SetHeight(level, id, kTop - 4 * step);
  AddEntry(level, numbers, {1001, 1002, kTop - 2 * step, kLanguageMenu, "Opt_Language"});
  std::vector<std::uint32_t> entries{numbers.sound, numbers.rumble, 1001};
  const bool hasGraphics = AddGraphicsEntry(level, -step);
  if (hasGraphics)
    entries.push_back(NumberOf(level, "port\\settings-dark.tga", kNoObject));
  if (!hasGraphics)
    std::fprintf(stderr, "WARNING: The options menu is not as expected, so the graphics settings are only in the pause menu\n");
  else if (hasDisc) { // AddGraphicsEntry has taken the numbers after the highest one
    AddEntry(level, numbers, {1101, 1102, kTop - 4 * step, kDiscPage, kDiscPage, 0x10});
    entries.push_back(1101);
  }
  entries.push_back(numbers.save);
  JoinEntries(level, entries);
  RemoveDefault(level, numbers);
}

// The prototype has the other languages, but they cannot be chosen there yet.
void LetTakeFocus(LinkedLevel& level, std::uint32_t id) {
  constexpr int kCanHaveFocus = 1;
  Object* const object = Find(level, id);
  if (!object || !object->widget)
    return;
  for (TextPart& part : object->widget->parts)
    if (part.name == "w_sp")
      part.numbers = {static_cast<double>(static_cast<int>(part.Number()) | kCanHaveFocus)};
}

void ChangeLanguages(LinkedLevel& level, int language, const std::string& after) {
  const std::uint32_t kEnglish = NumberOf(level, "\\Lang_English-Dark.tga", 19), kManagerOfFlags = ManagerOf(level, "DeityNoFade", 22);
  constexpr int kBritish = 2;
  const std::pair<int, std::uint32_t> kEntries[] = {{3, NumberOf(level, "\\Lang_French-Dark.tga", 18)}, // languages and their objects
                                                   {4, NumberOf(level, "\\Lang_German-Dark.tga", 3)}, // not in the prototype
                                                   {6, NumberOf(level, "\\Lang_Spanish-Dark.tga", 17)},
                                                   {7, NumberOf(level, "\\Lang_Italian-Dark.tga", 16)}};
  std::uint32_t now = kEnglish;
  for (const auto& [number, id] : kEntries)
    now = number == language && id != kNoObject ? id : now;
  LetTakeFocus(level, kEnglish);
  for (const auto& [number, id] : kEntries)
    LetTakeFocus(level, id);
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

// Puts "Custom Worlds" in the place of "Mods", and that below it. Both are made of the same entry.
void AddWorldsEntry(LinkedLevel& level, std::uint32_t mods, std::uint32_t brightMods) {
  constexpr std::uint32_t kNew = 1201, kNewBright = 1202;
  constexpr float kStep = 6.6f; // the distance between the entries
  const Object *const normal = Find(level, mods), *const bright = Find(level, brightMods);
  if (!normal || !bright)
    return;
  const auto rename = [&](std::uint32_t& id) { id = id == mods ? kNew : id == brightMods ? kNewBright : id; };
  const auto make = [&](Object object, const char* ending) {
    rename(object.id);
    object.name = kWorldsPage;
    SetWidget(object, "w_bm", std::string(kWorldsPage) + ending, 0);
    ChangeLinks(object, [&](Link& link) {
      for (LinkEvent& event : link.events) {
        rename(event.id);
        if (event.kind == EventKind::Level)
          Set(event.parameters, "ln", kWorldsPage, 0);
      }
    });
    return object;
  };
  Object made = make(*normal, "-dark.tga"), madeBright = make(*bright, "-light.tga");
  for (Object& object : level.objects) // what others tell "Mods", such as to appear
    if (object.id != mods && object.id != brightMods)
      ChangeLinks(object, [&](Link& link) {
        const std::vector<LinkEvent> events = link.events;
        for (LinkEvent event : events)
          if ((event.id == mods || event.id == brightMods) && event.kind != EventKind::Focus) {
            rename(event.id);
            link.events.push_back(std::move(event));
          }
      });
  SetHeight(level, mods, normal->position[1] - kStep);
  SetHeight(level, brightMods, bright->position[1] - kStep);
  level.objects.push_back(std::move(made));
  level.objects.push_back(std::move(madeBright));
}

// The prototype has one more entry, "Free Strategy Guide", where "Mods" goes. All others move closer together.
void MakeRoomForWorlds(LinkedLevel& level, std::uint32_t options, std::uint32_t mods, std::uint32_t brightMods) {
  const auto number = [&](const char* picture) { return NumberOf(level, picture, kNoObject); };
  const std::uint32_t guide = number("\\Opt_FREE-Dark.tga");
  if (guide == kNoObject)
    return;
  constexpr float kTop = 14.95f, kStep = 5.2f; // the guide has three lines, so it stays where it is
  const std::pair<std::uint32_t, std::uint32_t> entries[] = {{number("\\Opt_LoadGame-Night.tga"), number("\\Opt_LoadGame-Light.tga")},
                                                            {number("\\Opt_NewGame-Dark.tga"), number("\\Opt_NewGame-Light.tga")},
                                                            {options, number("\\Options-Light.tga")},
                                                            {1201, 1202},
                                                            {mods, brightMods}};
  std::vector<std::uint32_t> order;
  for (const auto& [normal, bright] : entries) {
    const float height = kTop - kStep * static_cast<float>(order.size());
    SetHeight(level, normal, height);
    SetHeight(level, bright, height);
    order.push_back(normal);
  }
  order.push_back(guide);
  JoinEntries(level, order);
}

void ChangeMainMenu(LinkedLevel& level, bool hasMods, bool hasWorlds) {
  const std::uint32_t kOptions = NumberOf(level, "\\Options-Dark.tga", 8), kExtras = NumberOf(level, "\\Opt_Extras-Dark.tga", 2),
                      kExtrasBright = NumberOf(level, "\\Opt_Extras-Light.tga", 1);
  const bool isLast = !hasMods || !MakeModsEntry(level, kExtras, kExtrasBright, kOptions); // Options
  if (isLast)
    std::erase_if(level.objects, [&](const Object& object) { return object.id == kExtras || object.id == kExtrasBright; });
  else if (hasWorlds) {
    AddWorldsEntry(level, kExtras, kExtrasBright);
    MakeRoomForWorlds(level, kOptions, kExtras, kExtrasBright);
  }
  Object* const options = Find(level, kOptions);
  if (!options)
    return;
  std::vector<Link> links = options->links.All();
  if (isLast) // the prototype names "Extras", which is gone now. The one after it is next.
    for (Link& link : links)
      for (LinkEvent& event : link.events)
        if (event.kind == EventKind::Focus && event.id == kExtras) {
          event.id = kOptions;
          Set(event.parameters, "a", "", 3);
        }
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

// "Settings" between "Inventory" and "Quit". It is made of the first, and those above it move up,
// or "Quit" moves down where the title is in the way. These entries are texts, not pictures.
void ChangePauseMenu(LinkedLevel& level, const std::string& word) {
  constexpr std::uint32_t kNew = 1301;
  const auto find = [&](std::string_view name) {
    const auto found = std::find_if(level.objects.begin(), level.objects.end(), [&](const Object& object) { return object.widget && SameName(object.name, name); });
    return found == level.objects.end() ? nullptr : &*found;
  };
  const Object *const inventory = find("Inventory"), *const quit = find("Quit");
  if (!inventory || !quit) {
    std::fprintf(stderr, "WARNING: The pause menu is not as expected, so the settings are only in the options\n");
    return;
  }
  const std::uint32_t kInventory = inventory->id, kQuit = quit->id;
  const float height = inventory->position[1], step = height - quit->position[1];
  Object made = *inventory;
  made.id = kNew;
  made.name = "Settings";
  std::erase_if(made.widget->parts, [](const TextPart& part) { return part.name == "w_tmf" || part.name == "w_tmn"; });
  SetWidget(made, "w_t", word, 0);
  ChangeLinks(made, [&](Link& link) {
    const std::uint32_t felt = link.cause.parameters.Bits("any") | link.cause.parameters.Bits("agc");
    if (link.cause.kind == CauseKind::ControllerButton && (felt & MenuButton::kA) != 0) {
      std::erase_if(link.events, [](const LinkEvent& event) { return event.kind != EventKind::PlaySound; });
      LinkEvent open;
      open.kind = EventKind::Level;
      open.name = "Level";
      open.id = kNew;
      Set(open.parameters, "do", "", 0x10); // on top
      Set(open.parameters, "ln", std::string(kGraphicsPage), 0);
      link.events.push_back(std::move(open));
    }
    for (LinkEvent& event : link.events)
      event.id = event.id == kInventory ? kNew : event.id;
  });
  // While he goes to the hub, no entry can be chosen. Only "Quit" is never forbidden for another reason.
  for (Object& object : level.objects)
    if (object.id != kQuit)
      ChangeLinks(object, [&](Link& link) {
        const std::vector<LinkEvent> events = link.events;
        for (LinkEvent event : events)
          if (const int how = event.parameters.Integer("a"); event.kind == EventKind::Focus && event.id == kQuit && (how == 6 || how == 7)) {
            event.id = kNew;
            link.events.push_back(std::move(event));
          }
      });
  const Object *const title = find("PAUSED"), *const top = find("Continue");
  if (title && top && title->position[1] - top->position[1] < 2.5f * step) { // in the prototype for the PlayStation 2
    made.place[1][3] -= step;
    made.position[1] -= step;
    SetHeight(level, kQuit, quit->position[1] - step);
  } else {
    for (const char* const name : {"Inventory", "Warp to Hub", "Continue"})
      if (const Object* const object = find(name))
        SetHeight(level, object->id, object->position[1] + step);
  }
  level.objects.push_back(std::move(made));
}

} // namespace

void AddPortEntries(const std::string& name, int language, const std::string& afterLanguage, LinkedLevel& level, bool hasMods, bool hasDisc,
                    bool hasWorlds) {
  if (SameFileName(name, kOptionsMenu))
    ChangeOptions(level, hasDisc);
  else if (SameFileName(name, kLanguageMenu))
    ChangeLanguages(level, language, afterLanguage.empty() ? kOptionsMenu : afterLanguage);
  else if (SameFileName(name, kPauseMenu))
    ChangePauseMenu(level, SettingsTitle(language));
  else if (SameFileName(name, kMainMenu))
    ChangeMainMenu(level, hasMods, hasWorlds);
}

} // namespace vexxed
