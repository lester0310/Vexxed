#include "find_water.hpp"

#include <map>
#include <memory>
#include <optional>
#include <string>

namespace vexxed {
namespace {

std::optional<Water::Shape> ShapeOf(const std::string& code) {
  using Shape = Water::Shape;
  return code == "BoxRegion" || code == "SplitRegion" ? std::optional(Shape::Box) :
         code == "CylinderRegion" ? std::optional(Shape::Cylinder) : code == "SphereRegion" ? std::optional(Shape::Sphere) :
         code == "ComplexRegion" ? std::optional(Shape::Mesh) : std::nullopt;
}

class Finder {
public:
  Finder(const LinkedLevel& level, const Level::ReadFile& read) : m_level(level), m_read(read), m_parts(level.objects.size()) {}

  std::vector<Water> Run() {
    for (std::size_t i = 0; i < m_level.objects.size(); ++i)
      CollectParts(i);
    std::vector<Water> found;
    for (std::size_t i = 0; i < m_level.objects.size(); ++i) {
      // What belongs to another region counts only through that one.
      if (!m_parts[i].isPart && m_level.objects[i].region.density > 0 && IsRegion(i))
        found.push_back(Make(i, 0));
    }
    return found;
  }

private:
  struct Parts {
    std::vector<std::size_t> added, removed;
    bool isPart = false;
  };

  bool IsRegion(std::size_t i) const {
    return m_level.objects[i].region.isOn && ShapeOf(m_level.objects[i].type->code).has_value();
  }

  // CLinkEventToMerge
  void CollectParts(std::size_t i) {
    if (!ShapeOf(m_level.objects[i].type->code))
      return;
    for (const Link& link : m_level.objects[i].links.All()) {
      if (link.cause.kind != CauseKind::Setup)
        continue;
      for (const LinkEvent& event : link.events) {
        if (event.kind != EventKind::MergeRegion)
          continue;
        auto& parts = event.parameters.Integer("type") == 0 ? m_parts[i].added : m_parts[i].removed;
        for (const std::size_t other : m_level.FindTargets(event.target, event.id, event.targetName, i)) {
          if (other == i || !ShapeOf(m_level.objects[other].type->code))
            continue;
          parts.push_back(other);
          m_parts[other].isPart = true;
        }
      }
    }
  }

  Water Make(std::size_t i, int depth) {
    constexpr int kDeepest = 4; // so that two that belong to each other do no harm
    const auto& object = m_level.objects[i];
    Water water;
    water.shape = *ShapeOf(object.type->code);
    water.place = object.place;
    water.object = i;
    water.drag = object.region.drag;
    if (water.shape == Water::Shape::Mesh)
      water.mesh = FindMesh(object.type->model);
    if (depth == kDeepest)
      return water;
    for (const std::size_t part : m_parts[i].added)
      if (IsRegion(part))
        water.added.push_back(Make(part, depth + 1));
    for (const std::size_t part : m_parts[i].removed)
      if (IsRegion(part))
        water.removed.push_back(Make(part, depth + 1));
    return water;
  }

  std::shared_ptr<const CollisionMesh> FindMesh(const std::string& model) {
    const auto [found, isNew] = m_meshes.try_emplace(model);
    if (isNew) {
      std::string error;
      const auto data = m_read(model, error);
      if (auto mesh = data ? CollisionMesh::Parse(*data, error) : std::nullopt)
        found->second = std::make_shared<const CollisionMesh>(std::move(*mesh));
    }
    return found->second;
  }

  const LinkedLevel& m_level;
  const Level::ReadFile& m_read;
  std::vector<Parts> m_parts;
  std::map<std::string, std::shared_ptr<const CollisionMesh>> m_meshes;
};

} // namespace

std::vector<Water> FindWater(const LinkedLevel& level, const Level::ReadFile& read) { return Finder(level, read).Run(); }

} // namespace vexxed
