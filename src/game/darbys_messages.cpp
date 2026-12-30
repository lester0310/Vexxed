// What begins and ends Darby's messages while Vexx plays. See LinkedLevel::AddDarbysMessages.
#include "level_effects.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <memory>
#include <utility>

namespace vexxed {
namespace {

std::string FileName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

} // namespace

// The original adds AutoSpawnAdministrator to each level of the worlds, but not to the menus (JinxedLevel.cpp, LEVEL_WORLD). Its
// links begin the messages, and open and close the level with Darby's head. The levels of the Xbox also ask it by its name to play or
// stop their music, such as after the first scene of Timberdale. The others are for the pause menu and the black bars, which the port
// has in its own way.
void LinkedLevel::AddDarbysMessages(const Level::ReadFile& read) {
  constexpr char kAdministrator[] = "data\\actors\\devices\\autospawnadministrator\\autospawnadministrator.atr";
  std::string error;
  const auto data = read(kAdministrator, error);
  const auto file = data ? ParseCompiledText(*data, error) : std::nullopt;
  if (!file)
    return;
  const TypeLinks all = ReadTypeLinks(*file);
  std::vector<Link> links;
  const auto isForHead = [](const LinkEvent& event) {
    return event.kind == EventKind::Level && FileName(event.parameters.Text("ln")).ends_with(kDarbysHead);
  };
  const auto isMusic = [](const LinkParameters& parameters) {
    const std::string_view name = parameters.Text("name");
    return name == "PlayMusic" || name == "StopMusic";
  };
  const auto asksForMusic = [&](const LinkEvent& event) { return event.kind == EventKind::Name && isMusic(event.parameters); }; // as day or night begins
  for (const Link& link : all.links.All())
    if ((link.cause.kind == CauseKind::Name && isMusic(link.cause.parameters)) ||
        std::any_of(link.events.begin(), link.events.end(), asksForMusic) ||
        (link.cause.kind == CauseKind::History && FileName(link.cause.parameters.Text("hstf")).ends_with("\\darbyhead.hst")) ||
        std::any_of(link.events.begin(), link.events.end(), isForHead))
      links.push_back(link);
  if (links.empty())
    return;
  auto type = std::make_shared<Type>();
  type->file = kAdministrator;
  type->links.links = LinkSet(std::move(links));
  Object& administrator = objects.emplace_back();
  administrator.name = "admin"; // the events for the music look for this name
  administrator.type = std::move(type);
}

} // namespace vexxed
