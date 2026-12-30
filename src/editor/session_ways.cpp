// What the search for traps needs to know about the open world, see reach.hpp.
#include "session.hpp"

#include "arenas.hpp"
#include "link_parts.hpp"
#include "path_edit.hpp"
#include "world_objects.hpp"
#include "zones.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr float kEach = 1.5f; // meters between the places of something that takes him along

bool Has(const std::string& type, std::initializer_list<const char*> parts) {
  return std::any_of(parts.begin(), parts.end(), [&](const char* part) { return type.find(part) != std::string::npos; });
}

// All over the box
std::vector<Vector> PlacesIn(const Vector& low, const Vector& high) {
  constexpr float kMostSteps = 24;
  std::array<int, 3> count{};
  for (std::size_t i = 0; i < 3; ++i)
    count[i] = static_cast<int>(std::clamp(std::ceil((high[i] - low[i]) / (2 * kEach)), 1.0f, kMostSteps));
  std::vector<Vector> out;
  for (int x = 0; x <= count[0]; ++x)
    for (int y = 0; y <= count[1]; ++y)
      for (int z = 0; z <= count[2]; ++z)
        out.push_back({low[0] + (high[0] - low[0]) * static_cast<float>(x) / static_cast<float>(count[0]), low[1] + (high[1] - low[1]) * static_cast<float>(y) / static_cast<float>(count[1]),
                       low[2] + (high[2] - low[2]) * static_cast<float>(z) / static_cast<float>(count[2])});
  return out;
}

void AddOver(const std::array<Vector, 3>& corners, std::vector<Vector>& out) {
  const float longest = std::max({Length(corners[1] - corners[0]), Length(corners[2] - corners[1]), Length(corners[0] - corners[2])});
  const int steps = static_cast<int>(std::clamp(std::ceil(longest / kEach), 1.0f, 60.0f));
  for (int i = 0; i <= steps; ++i)
    for (int k = 0; i + k <= steps; ++k)
      out.push_back(corners[0] + (corners[1] - corners[0]) * (static_cast<float>(i) / static_cast<float>(steps)) + (corners[2] - corners[0]) * (static_cast<float>(k) / static_cast<float>(steps)));
}

Box BoxOf(const Stage::Thing& thing) {
  if (thing.shape == Stage::Shape::None)
    return {thing.low, thing.high};
  Box out{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
  for (int corner = 0; corner < 8; ++corner) {
    const Vector place = Transform(thing.shapePlace, {corner & 1 ? 0.5f : -0.5f, corner & 2 ? 0.5f : -0.5f, corner & 4 ? 0.5f : -0.5f});
    for (std::size_t i = 0; i < 3; ++i) {
      out.low[i] = std::min(out.low[i], place[i]);
      out.high[i] = std::max(out.high[i], place[i]);
    }
  }
  return out;
}

bool Kills(const TextNode& object) {
  constexpr double kSurely = 100;
  constexpr int kVexx = 8;
  return Setting(object, "ad_td") >= kSurely && (static_cast<int>(Setting(object, "ad_ty")) & kVexx) != 0;
}

void AddGround(const World& world, const Session::Ground& ground, Terrain& out) {
  const Matrix place = world.Place();
  Carrier walls{{}, 1.8f};
  for (std::size_t i = 0; i < ground.Solid().faces.size(); ++i) {
    std::array<Vector, 3> corners;
    for (std::size_t k = 0; k < 3; ++k)
      corners[k] = Transform(place, ground.Solid().faces[i].corners[k]);
    const Surface surface = ground.surfaces[i];
    if (surface == Surface::Air)
      continue;
    out.faces.push_back({corners, world.bothSides, true});
    if (surface == Surface::Climbable || surface == Surface::MonkeyBar)
      AddOver(corners, walls.places);
    if (surface == Surface::Lava) {
      Box box{corners[0], corners[0]};
      for (const Vector& corner : corners)
        for (std::size_t k = 0; k < 3; ++k) {
          box.low[k] = std::min(box.low[k], corner[k] - 0.1f);
          box.high[k] = std::max(box.high[k], corner[k] + 0.1f);
        }
      out.deadly.push_back(box);
    }
  }
  // Walls that are far from each other are not one: each cell of this size is a carrier, and those side by side reach each other.
  std::map<std::array<int, 3>, Carrier> cells;
  constexpr float kCell = 6;
  for (const Vector& one : walls.places) {
    std::array<int, 3> cell;
    for (std::size_t k = 0; k < 3; ++k)
      cell[k] = static_cast<int>(std::floor(one[k] / kCell));
    cells.try_emplace(cell, Carrier{{}, walls.reach}).first->second.places.push_back(one);
  }
  for (auto& [cell, carrier] : cells)
    out.carriers.push_back(std::move(carrier));
}

} // namespace

Reach Session::FindWays() const {
  Terrain terrain;
  const LevelDocument& document = m_project.levels.at(Level()).document;
  AddGround(m_world, m_ground, terrain);
  terrain.lowest = m_world.lowest.value_or(m_stage->Low()[1] - 20);
  if (const auto vexx = FindType(document, kVexx))
    terrain.start = VectorOf(*document.Find(*vexx), "pos") - Vector{0, kVexxMiddle, 0};
  const auto own = OwnModelsOf(document);
  std::vector<Key> ofBosses; // the fight brings their heart to him
  for (const Arena& arena : Arenas())
    for (const Key key : ArenaIn(document, arena))
      ofBosses.push_back(key);
  for (const auto& [key, thing] : m_stage->Things()) {
    if (thing.kind == Kind::Path)
      continue;
    const std::string type = TypeOf(*thing.node);
    const Box box = BoxOf(thing);
    if (thing.kind == Kind::Pickup && std::find(ofBosses.begin(), ofBosses.end(), key) == ofBosses.end())
      terrain.wanted.push_back({key, thing.place});
    if (thing.shape != Stage::Shape::None && Kills(*thing.node)) {
      terrain.deadly.push_back(box);
      continue;
    }
    const auto path = PathOf(document, key);
    const Stage::Thing* const way = path && thing.kind != Kind::Enemy ? m_stage->Find(*path) : nullptr;
    if (way && !way->way.empty()) {
      Carrier rides{{}, std::max({3.0f, (box.high[0] - box.low[0]) / 2 + 2, (box.high[2] - box.low[2]) / 2 + 2})};
      const Vector top{thing.place[0], box.high[1], thing.place[2]};
      for (const Vector& point : way->way)
        rides.places.push_back(top + point - way->way.front());
      terrain.carriers.push_back(std::move(rides));
    } else if (Setting(*thing.node, "density") > 0 || Setting(*thing.node, "lineareffect") > 0 || Has(type, {"\\fluids\\", "updraft", "pole", "rope", "vine", "ladder"})) {
      terrain.carriers.push_back({PlacesIn(box.low, box.high)});
    } else if (Has(type, {"trampoline", "bounc", "spring"})) {
      constexpr float kThrown = 14;
      terrain.carriers.push_back({{Vector{thing.place[0], box.high[1], thing.place[2]}}, 6, kHighestJump, kThrown});
    }
    const auto model = std::find_if(own.begin(), own.end(), [&](const OwnEntry& one) { return one.model.type == type; });
    if (model != own.end() && !model->model.isSolid)
      continue;
    if (model != own.end() || thing.kind == Kind::Platform || thing.kind == Kind::Prop || thing.kind == Kind::Device)
      for (const auto& corners : m_stage->TrianglesOf(thing))
        terrain.faces.push_back({corners, true, model != own.end() && !way});
  }
  return FindReach(terrain);
}

} // namespace vexxed::editor
