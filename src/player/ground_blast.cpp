#include "player/ground_blast.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

std::optional<Vector> GroundBlast::Update(float seconds, const SolidWorld& world, std::span<const Target> targets) {
  if (m_left <= 0)
    return std::nullopt;
  const float way = kSpeed * std::min(seconds, m_left);
  m_left -= seconds;
  float free = way;
  if (const auto hit = world.FindHit(m_place, {0, -way, 0}, 0))
    free = way * hit->fraction;
  bool hits = free < way;
  for (const Target& target : targets) {
    const float beside = std::hypot(m_place[0] - target.middle[0], m_place[2] - target.middle[2]);
    if (beside >= target.radius)
      continue;
    const float half = std::sqrt(target.radius * target.radius - beside * beside), above = m_place[1] - target.middle[1];
    if (above < -half || above - half > free)
      continue;
    free = std::max(above - half, 0.0f);
    hits = true;
  }
  m_place[1] -= free;
  if (!hits)
    return std::nullopt;
  m_left = 0;
  return m_place;
}

} // namespace vexxed
