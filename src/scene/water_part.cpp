#include "scene/water_part.hpp"

#include <cmath>
#include <random>

namespace vexxed {

void WaterPart::Add(std::size_t modelIndex, std::vector<PlacedModel>& level, const SolidWorld& solids,
                    const Level::Object::Water& settings) {
  PlacedModel& model = level[modelIndex];
  if (model.places.empty())
    return;
  const Matrix& place = model.places[0];
  const auto size = [&](std::size_t axis) { return std::hypot(place[0][axis], place[1][axis], place[2][axis]); };
  const auto isWater = [&](const Vector& middle) {
    const auto hit = solids.FindHit(Transform(place, middle), {0, -10000, 0}, 0);
    return hit && (hit->kinds & CollisionMesh::Face::kClimbable) == 0;
  };
  std::minstd_rand random(static_cast<unsigned int>(modelIndex) + 1);
  m_waters.push_back({modelIndex, WaterSurface({settings.tesselation, settings.viscosity, settings.height}, size(0), size(2), isWater, random)});
  m_waters.back().surface.Build(model.model);
}

void WaterPart::Update(std::vector<PlacedModel>& level, float seconds) const {
  for (const Water& water : m_waters)
    water.surface.Move(level[water.model].model, seconds);
}

} // namespace vexxed
