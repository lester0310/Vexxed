#include "blow_targets.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;

// How near the way from one point to another comes to a third one
float Distance(const Vector& from, const Vector& to, const Vector& point) {
  const Vector way = to - from;
  const float square = Dot(way, way);
  const float part = square > 0 ? std::clamp(Dot(point - from, way) / square, 0.0f, 1.0f) : 0;
  const Vector left = point - (from + way * part);
  return std::sqrt(Dot(left, left));
}

} // namespace

BlowTargets::BlowTargets(const LinkedLevel& level) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const LinkedLevel::Object& object = level.objects[i];
    if (!object.type || object.type->targets.empty())
      continue;
    if (const float health = object.health.value_or(object.type->health); health > 0)
      m_targets.push_back({i, &object.type->targets, health});
  }
}

std::vector<BlowTargets::Hit> BlowTargets::Strike(const LevelLinks& links, const Vector& from, const Vector& to, float radius, int number,
                                                  float damage) {
  std::vector<Hit> hits;
  if (damage <= 0)
    return hits;
  for (Target& target : m_targets) {
    const LevelLinks::State& state = links.Get(target.object);
    if (target.health <= 0 || target.struck == number || !state.IsSolid())
      continue;
    const bool isHit = std::any_of(target.balls->begin(), target.balls->end(), [&](const LinkedLevel::Ball& ball) {
      return Distance(from, to, Transform(state.place, ball.middle)) <= radius + ball.radius * state.scale[0];
    });
    if (!isHit)
      continue;
    target.struck = number;
    target.health = std::max(target.health - damage, 0.0f);
    hits.push_back({target.object, target.health});
  }
  return hits;
}

} // namespace vexxed
