#include "poles.hpp"

#include "files/compiled_text.hpp"

#include <cmath>
#include <cstdint>
#include <map>

namespace vexxed {
namespace {

// The setting TYPE tells the kinds of an object. In the game, no single object has its own; only its type does.
bool IsPole(const std::string& file, const Level::ReadFile& read) {
  constexpr std::int64_t kPole = 0x20000000;
  std::string error;
  const auto data = read(file, error);
  const auto parts = data ? ParseCompiledText(*data, error) : std::nullopt;
  if (!parts)
    return false;
  bool isPole = false;
  for (const TextPart& actor : *parts) {
    if (actor.name != "actor")
      continue;
    for (const TextPart& settings : actor.parts) {
      if (settings.name != "actor_variables")
        continue;
      if (const TextPart* kinds = settings.Find("type"))
        isPole = (static_cast<std::int64_t>(kinds->Number()) & kPole) != 0;
    }
  }
  return isPole;
}

} // namespace

std::vector<Pole> FindPoles(const LinkedLevel& level, const Level::ReadFile& read) {
  std::map<const LinkedLevel::Type*, bool> known;
  std::vector<Pole> poles;
  for (const auto& object : level.objects) {
    const auto [type, isNew] = known.try_emplace(object.type.get());
    if (isNew)
      type->second = IsPole(object.type->file, read);
    if (!type->second)
      continue;
    // PoleTopExtent and PoleBottomExtent: its size is its length.
    const Matrix& place = object.place;
    poles.push_back({{place[0][3], place[1][3], place[2][3]}, std::hypot(place[0][1], place[1][1], place[2][1]) / 2});
  }
  return poles;
}

} // namespace vexxed
