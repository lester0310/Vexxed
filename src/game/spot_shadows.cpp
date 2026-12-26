#include "spot_shadows.hpp"

#include "files/tree_archive.hpp"

namespace vexxed {

SpotShadows::SpotShadows(const LinkedLevel& level) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const auto& object = level.objects[i];
    if (!object.shadow.IsEmpty() && object.shadow.height > 0)
      m_spots.push_back({i, object.shadow, CleanFileName(object.type->code).starts_with("bosses:")});
  }
}

// CActor::Render and RenderShadow
std::vector<SpotShadows::Spot> SpotShadows::Find(const LevelLinks& links, const SolidWorld& solids, const Vector& camera,
                                                 const std::optional<Vexx>& vexx) const {
  std::vector<Spot> spots;
  for (const Owner& owner : m_spots) {
    const LevelLinks::State& state = links.Get(owner.object);
    const Vector& position = vexx && vexx->object == owner.object ? vexx->position : state.position;
    const float opacity = owner.isBoss ? 1 : SpotShadow::Opacity(vector_math::Length(vector_math::operator-(position, camera)));
    if (!state.IsDrawn() || opacity <= 0)
      continue;
    if (const auto ground = solids.FindHit(position, {0, -owner.shadow.height, 0}, 0))
      spots.push_back({owner.shadow.Place(ground->point, ground->normal, ground->fraction, state.scale), opacity});
  }
  return spots;
}

} // namespace vexxed
