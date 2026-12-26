#include "flying_things.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

// Trajectory::FindLaunchForTime
Vector SpeedToReach(const Vector& way, float seconds, float gravity) {
  if (seconds <= 0)
    return {};
  return way * (1 / seconds) + Vector{0, gravity * seconds / 2, 0};
}

// Trajectory::FindLaunchForPath: a curve through the start, the point in the middle and the end
float SpeedToRise(const Vector& way, float height, float gravity) {
  const float distance = std::hypot(way[0], way[2]);
  const float bend = 2 * height - way[1]; // twice how much higher the middle is than the straight way
  if (distance < 0.001f || bend <= 0.0005f)
    return 0;
  const float slope = (4 * height - way[1]) / distance;
  return slope * distance * std::sqrt(gravity / 2 / (2 * bend));
}

float DistanceToPrey(const Prey& prey, const Vector& point) {
  constexpr float kRadius = 0.3f, kHalf = 0.29f; // he is as high as three balls
  Vector way = prey.position - point;
  way[1] = std::max(std::fabs(way[1]) - kHalf, 0.0f);
  return Length(way) - kRadius;
}

std::size_t FlyingThings::Add(FlyingThing thing) {
  thing.number = ++m_next;
  m_things.push_back(thing);
  return thing.number;
}

bool FlyingThings::Step(FlyingThing& thing, const SolidWorld& world, const Prey* prey) {
  constexpr float kStep = Creature::kStep, kPreyRadius = 0.3f, kPreyHalf = 0.29f; // he is as high as three balls
  thing.age += kStep;
  if (thing.age >= thing.lasts)
    return false;
  if (thing.isStuck)
    return true;
  thing.velocity[1] -= thing.gravity * kStep;
  Vector way = thing.velocity * kStep;
  const auto hit = world.FindHit(thing.position, way, thing.solid);
  if (hit)
    way = way * hit->fraction;
  if (prey && prey->isThere) {
    Vector to = prey->position - thing.position;
    to[1] = to[1] > 0 ? std::max(to[1] - kPreyHalf, 0.0f) : std::min(to[1] + kPreyHalf, 0.0f);
    const float length = Dot(way, way);
    const float part = length > 0 ? std::clamp(Dot(to, way) / length, 0.0f, 1.0f) : 0;
    if (Length(to - way * part) <= thing.radius + kPreyRadius) {
      thing.position = thing.position + way * part;
      m_events.push_back({Event::Kind::HitVexx, thing});
      return false;
    }
  }
  thing.position = thing.position + way;
  if (!hit)
    return true;
  thing.velocity = {};
  thing.isStuck = true;
  thing.lasts = std::min(thing.lasts, thing.age + thing.staysInWall);
  m_events.push_back({Event::Kind::HitWall, thing});
  return thing.staysInWall > 0;
}

const std::vector<FlyingThings::Event>& FlyingThings::Update(float seconds, const SolidWorld& world, const Prey* prey) {
  m_events.clear();
  m_waiting = m_things.empty() ? 0 : m_waiting + seconds;
  while (m_waiting >= Creature::kStep) {
    m_waiting -= Creature::kStep;
    std::erase_if(m_things, [&](FlyingThing& thing) {
      if (Step(thing, world, prey))
        return false;
      m_events.push_back({Event::Kind::Over, thing});
      return true;
    });
  }
  return m_events;
}

} // namespace vexxed
