#include "portals.hpp"

#include "files/tree_archive.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

// The game writes the folder of all its files as "$/Data/" or "$\Data\".
std::string LevelName(const std::string& written) {
  const std::string clean = CleanFileName(written);
  return clean.substr(std::min(clean.find("data\\"), clean.size()));
}

bool IsPortal(const LinkedLevel::Object& object) { return object.type->portal.has_value(); }

const TextPart* FindSetting(const LinkedLevel::Object& object, const char* name) {
  const TextPart* const own = object.portal ? object.portal->Find(name) : nullptr;
  return own ? own : object.type->portal->Find(name);
}

} // namespace

Portals::Portals(const LinkedLevel& level) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const LinkedLevel::Object& object = level.objects[i];
    if (!IsPortal(object))
      continue;
    const TextPart *to = FindSetting(object, "po_l"), *name = FindSetting(object, "po_n");
    const auto toPortal = Invert(object.place);
    if (!to || LevelName(to->text).empty() || !toPortal)
      continue; // TODO: those without a level lead to another place in the same one
    Vector half = object.type->size;
    for (float& side : half)
      side /= 2;
    m_portals.push_back({i, {LevelName(to->text), name ? name->text : ""}, *toPortal, object.type->middle, half});
  }
}

// CPortal::ActorIsCrossing
std::optional<Portals::Way> Portals::Update(const LevelLinks& links, const Vector& position) {
  const std::optional<Vector> last = std::exchange(m_before, position);
  if (!last)
    return std::nullopt;
  constexpr float kFarthest = 5; // in one frame; he has been put somewhere else if it is more
  for (const Portal& portal : m_portals) {
    const LevelLinks::State& state = links.Get(portal.object);
    if (!state.isOn || !state.IsDrawn())
      continue;
    const Vector from = Transform(portal.toPortal, *last), to = Transform(portal.toPortal, position);
    const auto isBeside = [&](std::size_t axis) { return std::fabs(to[axis] - portal.middle[axis]) > portal.half[axis]; };
    if (from[2] > 0 && to[2] <= 0 && from[2] - to[2] < kFarthest && !isBeside(0) && !isBeside(1))
      return portal.way;
  }
  return std::nullopt;
}

std::optional<Level::Start> Portals::FindExit(const LinkedLevel& level, const std::string& name, const SolidWorld& solids) {
  constexpr float kBefore = 1.2f;                              // in front of it, so that he does not go back at once
  constexpr float kRadius = 0.3f, kAbove = 0.1f; // of Vexx; he falls the rest
  for (const LinkedLevel::Object& object : level.objects) {
    if (object.name != name || !IsPortal(object))
      continue;
    const Vector& middle = object.type->middle;
    Vector place = Transform(object.place, {middle[0], middle[1], middle[2] + kBefore});
    const float down = object.type->size[1];
    const auto ground = solids.FindHit(place, {0, -down, 0}, kRadius);
    place[1] -= ground ? ground->fraction * down + kRadius - Vexx::kSole - kAbove : down / 2 - Vexx::kSole;
    return Level::Start{place, object.degrees[1] + 180}; // he looks towards smaller z
  }
  return std::nullopt;
}

} // namespace vexxed
