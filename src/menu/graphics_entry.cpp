#include "graphics_entry.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

constexpr std::string_view kFolder = "port\\";

const TextPart* PictureOf(const LinkedLevel::Object& object) {
  const TextPart* const settings = object.widget ? object.widget->Find("w_bm") : nullptr;
  return settings ? settings : object.widget && object.widget->Find("actor_variables") ? object.widget->Find("actor_variables")->Find("w_bm") : nullptr;
}

void SetPicture(TextPart& part, const std::string& picture) {
  if (part.name == "w_bm")
    part.text = picture;
  for (TextPart& inner : part.parts)
    SetPicture(inner, picture);
}

} // namespace

bool AddGraphicsEntry(LinkedLevel& options, float lower) {
  std::size_t entry = LinkedLevel::kNone, glow = entry, last = entry;
  std::uint32_t highest = 0;
  for (std::size_t i = 0; i < options.objects.size(); ++i) {
    highest = std::max(highest, options.objects[i].id);
    const TextPart* const picture = PictureOf(options.objects[i]);
    if (!picture)
      continue;
    const std::string name = picture->text;
    const auto is = [&](std::string_view wanted) { return name.size() >= wanted.size() && SameName(std::string_view(name).substr(name.size() - wanted.size()), wanted); };
    if (is("Opt_Default-Dark.tga"))
      entry = i;
    else if (is("Opt_Default-Light.tga"))
      glow = i;
    else if (is("Opt_SaveOptions-Dark.tga"))
      last = i;
  }
  if (entry == LinkedLevel::kNone || glow == LinkedLevel::kNone || last == LinkedLevel::kNone)
    return false;
  // What "Save options" does when it is chosen, but with another place to go, and without closing the menu
  const std::vector<Link>& saving = options.objects[last].links.All();
  const auto goes = std::find_if(saving.begin(), saving.end(), [](const Link& link) {
    return link.cause.kind == CauseKind::ControllerButton &&
           std::any_of(link.events.begin(), link.events.end(), [](const LinkEvent& event) { return event.kind == EventKind::Level && event.parameters.Text("ln").ends_with("SaveOptions.atr"); });
  });
  if (goes == saving.end())
    return false;
  Link chosen = *goes;
  std::erase_if(chosen.events, [](const LinkEvent& event) { return event.kind != EventKind::Level && event.kind != EventKind::PlaySound; });

  const std::map<std::uint32_t, std::uint32_t> ids{
      {options.objects[entry].id, highest + 1}, {options.objects[glow].id, highest + 2}, {options.objects[last].id, highest + 1}};
  const auto rename = [&](Link& link) {
    for (LinkEvent& event : link.events)
      if (const auto found = ids.find(event.id); found != ids.end())
        event.id = found->second;
  };
  for (LinkEvent& event : chosen.events)
    for (LinkParameters::Value& value : event.parameters.values) {
      if (value.name == "ln")
        value.text = kGraphicsPage;
      if (value.name == "do" && event.kind == EventKind::Level)
        value.number = 0x10; // on top
    }
  rename(chosen);

  // The messages "slide" and "exit" of the menu go to the new ones, too.
  for (LinkedLevel::Object& object : options.objects) {
    std::vector<Link> links = object.links.All();
    bool isChanged = false;
    for (Link& link : links)
      for (std::size_t i = link.events.size(); i > 0; --i) {
        LinkEvent event = link.events[i - 1];
        const std::string& told = event.parameters.Text("name");
        if (event.kind != EventKind::Name || (told != "slide" && told != "exit") || event.id == options.objects[last].id || !ids.contains(event.id))
          continue;
        event.id = ids.at(event.id);
        link.events.insert(link.events.begin() + static_cast<std::ptrdiff_t>(i), std::move(event));
        isChanged = true;
      }
    if (isChanged)
      object.links = LinkSet(std::move(links));
  }

  for (const std::size_t from : {entry, glow}) {
    LinkedLevel::Object copy = options.objects[from];
    copy.id = ids.at(copy.id);
    copy.name = from == entry ? "Graphics" : "Graphics Highlight";
    copy.position[1] -= lower;
    copy.place[1][3] -= lower;
    SetPicture(*copy.widget, std::string(kFolder) + (from == entry ? "graphics-dark.tga" : "graphics-light.tga"));
    std::vector<Link> links = copy.links.All();
    std::erase_if(links, [](const Link& link) { // what "Default" does when it is chosen
      return link.cause.kind == CauseKind::ControllerButton &&
             std::any_of(link.events.begin(), link.events.end(), [](const LinkEvent& event) { return event.kind == EventKind::Unhide; });
    });
    for (Link& link : links)
      rename(link);
    if (from == entry)
      links.push_back(chosen);
    copy.links = LinkSet(std::move(links));
    options.objects.push_back(std::move(copy));
  }
  return true;
}

bool AddGraphicsHint(LinkedLevel& pause, const std::string& word) {
  const auto ends = [](const LinkedLevel::Object& object, std::string_view picture) {
    const TextPart* const own = PictureOf(object);
    return own && own->text.size() >= picture.size() && SameName(std::string_view(own->text).substr(own->text.size() - picture.size()), picture);
  };
  const auto button = std::find_if(pause.objects.begin(), pause.objects.end(), [&](const auto& object) { return ends(object, "OSG_bf_a.tga"); });
  const auto text = std::find_if(pause.objects.begin(), pause.objects.end(), [](const auto& object) { return object.widget && SameName(object.name, "select"); });
  if (button == pause.objects.end() || text == pause.objects.end())
    return false;
  std::array<LinkedLevel::Object, 2> copies{*button, *text};
  const float move = -3 - copies[0].position[0]; // to the middle of the screen
  for (LinkedLevel::Object& copy : copies) {
    copy.id = 0;
    copy.links = {};
    copy.position[0] += move;
    copy.place[0][3] += move;
  }
  SetPicture(*copies[0].widget, "$/Data/Textures\\FrontEnd\\CONTROLS\\OSG_bf_x.tga");
  std::erase_if(copies[1].widget->parts, [](const TextPart& part) { return part.name == "w_tmf" || part.name == "w_tmn"; });
  copies[1].widget->parts.push_back({"w_t", word, {}, {}});
  for (LinkedLevel::Object& copy : copies)
    pause.objects.push_back(std::move(copy));
  return true;
}

} // namespace vexxed
