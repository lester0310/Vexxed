#include "expression_names.hpp"

#include "tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

// The names are those of the developers' computers: Y:\Data\... or $/\Data\...
std::string FileName(const TextPart* part) {
  const std::string clean = part ? CleanFileName(part->text) : "";
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

float NumberOf(const TextPart& part, const char* name) {
  const TextPart* const found = part.Find(name);
  const double value = found ? found->Number() : 0;
  return std::fabs(value) < 1e6 ? std::max(static_cast<float>(value), 0.0f) : 0.0f;
}

std::optional<ExpressionNames::Cue> ReadCue(const TextPart& event, const TextPart& expressions, float time) {
  const TextPart* const name = event.Find("n");
  if (event.text != "MorphExpr" || !name || event.Find("targetid"))
    return std::nullopt;
  const std::string wanted = CleanFileName(name->text); // small letters
  for (const TextPart& expression : expressions.parts) {
    if (expression.name != "mrph" || CleanFileName(expression.text) != wanted)
      continue;
    const std::string file = FileName(expression.Find("file"));
    if (file.empty())
      return std::nullopt;
    return ExpressionNames::Cue{file, time, NumberOf(event, "m"), NumberOf(event, "a"), NumberOf(event, "s"), NumberOf(event, "r")};
  }
  return std::nullopt;
}

const TextPart* EventsOf(const TextPart& link, const char* cause) {
  const TextPart* const found = link.Find("cause");
  return found && found->text == cause ? link.Find("events") : nullptr;
}

std::string NameIn(const TextPart* part) {
  const TextPart* const name = part ? part->Find("name") : nullptr;
  return name ? CleanFileName(name->text) : "";
}

// The event that starts all links with this name, or null
const TextPart* FindStart(const TextPart& events, const std::string& name) {
  for (const TextPart& event : events.parts) {
    if (event.text == "Name." && NameIn(&event) == name)
      return &event;
  }
  return nullptr;
}

} // namespace

ExpressionNames ExpressionNames::Read(const TextPart& actor, const TextPart& animation) {
  ExpressionNames names;
  names.file = FileName(animation.Find("morph_file"));
  const std::string animationFile = FileName(animation.Find("anim_file"));
  const TextPart* const lists = actor.Find("link_lists");
  const TextPart* const expressions = actor.Find("mmds");
  if (!lists || !expressions || animationFile.empty())
    return names;
  for (const TextPart& list : lists->parts) {
    if (list.name != "links" || FileName(&list) != animationFile)
      continue;
    for (const TextPart& link : list.parts) {
      const TextPart* const events = EventsOf(link, "Time");
      if (!events)
        continue;
      for (const TextPart& event : events->parts) {
        if (auto cue = ReadCue(event, *expressions, NumberOf(*link.Find("cause"), "time")))
          names.cues.push_back(std::move(*cue));
      }
    }
    break; // SetCurrentAnimationLinks in actor_time_events.cpp takes the first list
  }
  return names;
}

std::map<std::string, std::string> ExpressionNames::Files(const TextPart& actor) {
  std::map<std::string, std::string> files;
  if (const TextPart* const expressions = actor.Find("mmds"))
    for (const TextPart& expression : expressions->parts)
      if (std::string file = FileName(expression.Find("file")); expression.name == "mrph" && !file.empty())
        files.emplace(CleanFileName(expression.text), std::move(file));
  return files;
}

std::optional<BlinkNames> BlinkNames::Read(const TextPart& actor) {
  const TextPart* const links = actor.Find("links");
  const TextPart* const expressions = actor.Find("mmds");
  if (!links || !expressions)
    return std::nullopt;
  for (const TextPart& link : links->parts) {
    const TextPart* const events = EventsOf(link, "Name");
    const std::string name = events ? NameIn(link.Find("cause")) : "";
    const TextPart* const next = name.empty() ? nullptr : FindStart(*events, name);
    const bool begins = next && std::any_of(links->parts.begin(), links->parts.end(), [&](const TextPart& other) {
      const TextPart* const first = EventsOf(other, "Setup");
      return first && FindStart(*first, name);
    });
    if (!begins)
      continue;
    for (const TextPart& event : events->parts) {
      if (auto cue = ReadCue(event, *expressions, 0))
        return BlinkNames{std::move(*cue), NumberOf(event, "ed"), NumberOf(event, "ex"), NumberOf(*next, "ed"), NumberOf(*next, "ex")};
    }
  }
  return std::nullopt;
}

} // namespace vexxed
