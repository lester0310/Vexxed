#include "portals.hpp"

#include "files/tree_archive.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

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

float ReadDistance(const LinkedLevel::Object& object) {
  const TextPart* const part = FindSetting(object, "po_t");
  return part && std::isfinite(part->Number()) ? static_cast<float>(std::clamp(part->Number(), -1.0, 1e6)) : -1;
}

// CPortal::IsAutomatic: without the first bit of PO_F
bool LetsPass(const LinkedLevel::Object& object) {
  const TextPart* const flags = FindSetting(object, "po_f");
  return !flags || !(flags->Number() >= 1) || (static_cast<std::uint32_t>(std::min(flags->Number(), 4e9)) & 1) == 0;
}

Portals::Settings ReadSettings(const LinkedLevel::Object& object) {
  const auto num = [&](const char* name, float other) {
    const TextPart* const part = FindSetting(object, name);
    return part && std::isfinite(part->Number()) ? static_cast<float>(part->Number()) : other;
  };
  Portals::Settings out;
  out.status = num("status", 0) != 0;
  out.mirror = num("mirror", 0) != 0;
  out.snapshot = num("snapshot", 0) != 0;
  out.xFov = num("xfov", 60);
  out.yFov = num("yfov", 60);
  out.xResolution = static_cast<int>(num("xresolution", 256));
  out.yResolution = static_cast<int>(num("yresolution", 256));
  out.automaticDistance = ReadDistance(object);
  const TextPart* const flags = FindSetting(object, "po_f");
  out.automaticFlags = flags && flags->Number() >= 0 ? static_cast<std::uint32_t>(std::min(flags->Number(), 4e9)) : 0;
  return out;
}

std::size_t FindSameLevelTarget(const LinkedLevel& level, std::size_t self, std::string_view name) {
  for (std::size_t i = 0; i < level.objects.size(); ++i)
    if (i != self && level.objects[i].name == name && IsPortal(level.objects[i]))
      return i;
  return LinkedLevel::kNone;
}

Matrix UnscaledPlace(Matrix place) {
  for (std::size_t column = 0; column < 3; ++column) {
    const float size = std::hypot(place[0][column], place[1][column], place[2][column]);
    if (size > 0)
      for (std::size_t row = 0; row < 3; ++row)
        place[row][column] /= size;
  }
  return place;
}

// Around all points of a flat model, whose own axis `axis` leads away from its surface. Empty if they are all in a line
std::vector<Vector> OutlineOf(const Model& model, std::size_t axis) {
  constexpr float kStraight = 0.02f; // a corner that hardly is one is left out
  const std::size_t across = axis == 0 ? 2 : 0, up = axis == 1 ? 2 : 1;
  std::vector<Vector> points;
  for (const Model::Vertices& set : model.vertices)
    for (std::size_t i = 0; i < set.Count(); ++i)
      points.push_back(set.Position(i));
  std::sort(points.begin(), points.end(), [&](const Vector& a, const Vector& b) { return std::pair(a[across], a[up]) < std::pair(b[across], b[up]); });
  std::vector<Vector> outline;
  const auto addSide = [&](auto first, auto last) {
    const std::size_t start = outline.size();
    for (; first != last; ++first) {
      const Vector& next = *first;
      while (outline.size() >= start + 2) {
        const Vector &a = outline[outline.size() - 2], &b = outline.back();
        if ((b[across] - a[across]) * (next[up] - a[up]) - (b[up] - a[up]) * (next[across] - a[across]) > kStraight)
          break;
        outline.pop_back();
      }
      outline.push_back(next);
    }
    if (!outline.empty())
      outline.pop_back(); // the other side begins with it
  };
  addSide(points.begin(), points.end());
  addSide(points.rbegin(), points.rend());
  return outline.size() < 3 ? std::vector<Vector>{} : outline;
}

} // namespace

Portals::Portals(const LinkedLevel& level) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const LinkedLevel::Object& object = level.objects[i];
    if (!IsPortal(object))
      continue;
    const TextPart *to = FindSetting(object, "po_l"), *name = FindSetting(object, "po_n");
    const auto toPortal = Invert(object.place);
    if (!toPortal)
      continue;
    const std::string targetLevel = to ? LevelName(to->text) : std::string();
    const std::string entrance = name && !name->text.empty() ? name->text : object.name;
    const bool isSameLevel = targetLevel.empty();
    const std::size_t targetObject = isSameLevel ? FindSameLevelTarget(level, i, entrance) : LinkedLevel::kNone;
    if (isSameLevel && targetObject == LinkedLevel::kNone)
      continue; // snapshot painting or unlinked portal
    Vector half = object.type->size;
    for (float& side : half)
      side /= 2;
    const Vector& m = object.type->middle;
    std::vector<Vector> corners;
    for (const auto& [x, y] : {std::pair(-1.0f, -1.0f), {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}})
      corners.push_back({m[0] + x * half[0], m[1] + y * half[1], m[2]});
    const float lowY = object.scale[1] * (m[1] - half[1] * 1.4f);
    const float highY = object.scale[1] * (m[1] + half[1] * 1.4f);
    const Settings settings = ReadSettings(object);
    Portal portal{i, {targetLevel, entrance, isSameLevel, targetObject}, settings, *toPortal, m, half, lowY, highY,
                  std::move(corners), 2, settings.automaticDistance, LetsPass(object), false, std::nullopt, 0, {}};
    if (isSameLevel) {
      const Matrix here = UnscaledPlace(object.place);
      if (const auto back = Invert(here)) {
        const Matrix turn{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, 0}}};
        const auto& dest = level.objects[targetObject];
        portal.through = Multiply(PlaceObject(dest.position, dest.degrees, {1, 1, 1}), Multiply(turn, *back));
        constexpr float kRadians = 3.14159265f / 180;
        portal.rotationY = std::remainder((dest.degrees[1] + 180 - object.degrees[1]) * kRadians, 2 * 3.14159265f);
      }
    }
    m_portals.push_back(std::move(portal));
  }
}

Portals::Portal* Portals::FindPortal(std::size_t object) {
  const auto found = std::find_if(m_portals.begin(), m_portals.end(), [&](const Portal& p) { return p.object == object; });
  return found == m_portals.end() ? nullptr : &*found;
}

const Portals::Portal* Portals::FindPortal(std::size_t object) const {
  const auto found = std::find_if(m_portals.begin(), m_portals.end(), [&](const Portal& p) { return p.object == object; });
  return found == m_portals.end() ? nullptr : &*found;
}

std::optional<Portals::Settings> Portals::SettingsOf(std::size_t object) const {
  const Portal* const portal = FindPortal(object);
  return portal ? std::optional(portal->settings) : std::nullopt;
}

bool Portals::IsNear(const Portal& portal, const LevelLinks::State& state, const Vector& position, float factor) const {
  if (!state.isOn || !state.IsDrawn())
    return false;
  if (portal.distance < 0)
    return true;
  const float range = portal.distance * factor;
  const float flat = std::hypot(position[0] - state.position[0], position[2] - state.position[2]);
  if (flat > range)
    return false;
  const float dy = (position[1] - state.position[1]) / factor;
  return portal.highY <= portal.lowY || (dy >= portal.lowY && dy <= portal.highY);
}

bool Portals::IsInFront(const Portal& portal, const Vector& point, float distance) const {
  const Vector local = Transform(portal.toPortal, point);
  return local[2] > distance;
}

std::vector<Portals::Event> Portals::UpdateAutomatic(const LevelLinks& links, const Vector& position, bool isAlive) {
  std::vector<Event> events;
  for (Portal& portal : m_portals) {
    if (portal.distance == 0)
      continue;
    const LevelLinks::State& state = links.Get(portal.object);
    const float factor = portal.isOpen ? 1.1f : 1.0f;
    const bool near = m_automaticEnabled && isAlive && IsNear(portal, state, position, factor);
    if (!portal.isOpen && near) {
      portal.isOpen = true;
      events.push_back({Event::Kind::Opened, portal.object, portal.way.targetObject});
    } else if (portal.isOpen && !near) {
      portal.isOpen = false;
      portal.monitored.clear();
      events.push_back({Event::Kind::Closed, portal.object, portal.way.targetObject});
    }
  }
  return events;
}

void Portals::HandleFingeredActor(std::size_t portalObject, std::size_t targetObject, const LinkedLevel& level) {
  Portal* const portal = FindPortal(portalObject);
  if (!portal)
    return;
  if (targetObject == portalObject || targetObject >= level.objects.size()) {
    portal->way.targetObject = LinkedLevel::kNone;
    portal->through.reset();
    portal->monitored.clear();
    return;
  }
  portal->way.targetObject = targetObject;
  const Matrix here = UnscaledPlace(level.objects[portalObject].place);
  if (const auto back = Invert(here)) {
    const Matrix turn{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, 0}}};
    const auto& dest = level.objects[targetObject];
    portal->through = Multiply(PlaceObject(dest.position, dest.degrees, {1, 1, 1}), Multiply(turn, *back));
    constexpr float kRadians = 3.14159265f / 180;
    portal->rotationY = std::remainder((dest.degrees[1] + 180 - level.objects[portalObject].degrees[1]) * kRadians, 2 * 3.14159265f);
  }
}

void Portals::AddActorToMonitor(std::size_t portalObject, std::size_t actor, float distance, const Vector& position) {
  Portal* const portal = FindPortal(portalObject);
  if (!portal)
    return;
  const auto existing = std::find_if(portal->monitored.begin(), portal->monitored.end(), [&](const Monitored& m) { return m.actor == actor; });
  const bool inFront = IsInFront(*portal, position, distance);
  if (existing != portal->monitored.end()) {
    existing->distance = distance;
    existing->isInFront = inFront;
  } else {
    portal->monitored.push_back({actor, distance, inFront});
  }
}

void Portals::RemoveActorToMonitor(std::size_t portalObject, std::size_t actor) {
  if (Portal* const portal = FindPortal(portalObject))
    std::erase_if(portal->monitored, [&](const Monitored& m) { return m.actor == actor; });
}

std::vector<Portals::Crossing> Portals::UpdateNearbyActors(const LevelLinks& links, const std::function<Vector(std::size_t)>& positionOf) {
  std::vector<Crossing> crossed;
  for (Portal& portal : m_portals) {
    if (!links.Get(portal.object).isOn || !portal.through)
      continue;
    for (auto it = portal.monitored.begin(); it != portal.monitored.end();) {
      const bool wasInFront = it->isInFront;
      it->isInFront = IsInFront(portal, positionOf(it->actor), it->distance);
      if (wasInFront && !it->isInFront) {
        crossed.push_back({it->actor, portal.object, *portal.through, portal.rotationY});
        it = portal.monitored.erase(it);
      } else {
        ++it;
      }
    }
  }
  return crossed;
}

bool Portals::IsCloseToCrossing(std::size_t portalObject, const Vector& position, const std::optional<Vector>& camera) const {
  const Portal* const portal = FindPortal(portalObject);
  if (!portal)
    return false;
  constexpr float kNearPlane = 0.5f;
  const Vector local = Transform(portal->toPortal, position);
  const bool near = std::fabs(local[2]) <= kNearPlane &&
                    std::fabs(local[0] - portal->middle[0]) <= portal->half[0] &&
                    std::fabs(local[1] - portal->middle[1]) <= portal->half[1];
  if (!near)
    return false;
  return !camera || Transform(portal->toPortal, *camera)[2] >= 0;
}

void Portals::AddCrossPortalActor(std::size_t actor) {
  if (std::find(m_crossActors.begin(), m_crossActors.end(), actor) == m_crossActors.end())
    m_crossActors.push_back(actor);
}

void Portals::RemoveCrossPortalActor(std::size_t actor) {
  std::erase(m_crossActors, actor);
}

void Portals::TakeShapes(const LinkedLevel& level, const std::function<std::optional<Model>(const std::string&)>& read) {
  for (Portal& portal : m_portals) {
    const std::string& file = level.objects[portal.object].type->model;
    const auto model = file.empty() ? std::nullopt : read(file);
    if (!model)
      continue;
    const std::size_t axis = model->high[1] - model->low[1] < model->high[2] - model->low[2] ? 1 : 2;
    if (auto outline = OutlineOf(*model, axis); !outline.empty()) {
      portal.corners = std::move(outline);
      portal.axis = axis;
    }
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
    if (!portal.letsPass || !state.isOn || !state.IsDrawn())
      continue;
    const Vector from = Transform(portal.toPortal, *last), to = Transform(portal.toPortal, position);
    const auto isBeside = [&](std::size_t axis) { return std::fabs(to[axis] - portal.middle[axis]) > portal.half[axis]; };
    if (from[2] > 0 && to[2] <= 0 && from[2] - to[2] < kFarthest && !isBeside(0) && !isBeside(1))
      return portal.way;
  }
  return std::nullopt;
}

// CPortal::ActorIsNear
std::optional<Portals::Opening> Portals::FindOpening(const LevelLinks& links, const Vector& position) const {
  const Portal* nearest = nullptr;
  float least = 0;
  for (const Portal& portal : m_portals) {
    const LevelLinks::State& state = links.Get(portal.object);
    const float factor = portal.isOpen ? 1.1f : 1.0f;
    const float distance = std::hypot(position[0] - state.position[0], position[2] - state.position[2]);
    if (IsNear(portal, state, position, factor) && (!nearest || distance < least)) {
      nearest = &portal;
      least = distance;
    }
  }
  if (!nearest)
    return std::nullopt;
  const Matrix& place = links.Get(nearest->object).place;
  Opening opening{nearest->object, nearest->way, {}, {place[0][nearest->axis], place[1][nearest->axis], place[2][nearest->axis]}, place};
  for (const Vector& corner : nearest->corners)
    opening.corners.push_back(Transform(place, corner));
  return opening;
}

// CPortal::BuildThroughMatrices
std::optional<Matrix> Portals::Through(const Opening& opening, const LinkedLevel& other) {
  Matrix place = opening.place; // without the size, which changes while it opens
  for (std::size_t column = 0; column < 3; ++column) {
    const float size = std::hypot(place[0][column], place[1][column], place[2][column]);
    if (size <= 0)
      return std::nullopt;
    for (std::size_t row = 0; row < 3; ++row)
      place[row][column] /= size;
  }
  const auto back = Invert(place);
  const Matrix turn{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, 0}}}; // what goes in at the front comes out at the front
  for (std::size_t i = 0; i < other.objects.size(); ++i) {
    const LinkedLevel::Object& object = other.objects[i];
    if (opening.way.isSameLevel && i == opening.object)
      continue;
    if (back && object.name == opening.way.entrance && IsPortal(object))
      return Multiply(PlaceObject(object.position, object.degrees, {1, 1, 1}), Multiply(turn, *back));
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
