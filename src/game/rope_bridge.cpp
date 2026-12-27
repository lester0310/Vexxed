#include "rope_bridge.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vexxed {

using namespace vector_math;

void RopeSettings::Apply(const TextPart& settings) {
  const auto read = [&](const char* name, float& value) {
    const TextPart* part = settings.Find(name);
    if (const double number = part ? part->Number() : value; std::isfinite(number))
      value = static_cast<float>(std::clamp(number, 0.0, 1e4));
  };
  read("springtension", tension);
  read("damping", drag);
  read("objectmassscale", push);
  read("scaletime", pace);
  read("defmass", mass);
  read("defdamp", damping);
  read("gforce", gravity);
  read("au_d", farthest);
}

void RopeBridge::Join(const Plank& plank) {
  if (!m_hasBegun)
    m_planks.insert(std::upper_bound(m_planks.begin(), m_planks.end(), plank, [](const Plank& a, const Plank& b) { return a.order < b.order; }), plank);
}

// SetupSprings
void RopeBridge::Begin() {
  constexpr float kLeastMass = 0.0001f;
  m_hasBegun = true;
  m_forces.resize(m_planks.size());
  for (std::size_t i = 0; i < m_planks.size(); ++i) {
    Plank& plank = m_planks[i];
    if (plank.mass == -1)
      plank.mass = m_settings->mass;
    if (plank.mass < kLeastMass)
      plank.mass = 0;
    if (plank.damping == -1)
      plank.damping = m_settings->damping;
    if (i + 1 < m_planks.size())
      plank.untilNext = Length(m_planks[i + 1].position - plank.position);
  }
}

void RopeBridge::Update(float seconds, std::span<const std::size_t> grounds) {
  constexpr int kSteps = 12;
  constexpr float kLongest = 1 / 30.0f, kFaster = 3;
  if (!m_hasBegun)
    Begin();
  const float step = std::min(seconds, kLongest) * m_settings->pace * kFaster / kSteps;
  for (int i = 0; i < kSteps; ++i)
    Step(step, grounds);
}

// ApplyPassengerForcesToSprings, ApplyForces and Integrate
void RopeBridge::Step(float seconds, std::span<const std::size_t> grounds) {
  constexpr float kGravity = 9.8f / 60, kStrength = 8.4f;
  constexpr std::array<float, 3> kParts{1, 0.7f, 0.3f}; // of a weight: on its plank, the next ones, and those after them
  const std::size_t count = m_planks.size();
  std::fill(m_forces.begin(), m_forces.end(), Vector{});
  for (std::size_t i = 0; i < count; ++i)
    if (std::find(grounds.begin(), grounds.end(), m_planks[i].object) != grounds.end() && m_planks[i].mass != 0)
      for (std::size_t other = i - std::min<std::size_t>(i, 2); other < std::min(i + 3, count); ++other)
        m_forces[other][1] = -m_settings->push * kParts[other > i ? other - i : i - other];
  for (std::size_t i = 0; i < count; ++i) {
    m_forces[i][1] -= kGravity * m_settings->gravity * m_planks[i].mass;
    m_forces[i] = m_forces[i] - m_planks[i].velocity * m_settings->drag;
  }
  for (std::size_t i = 0; i + 1 < count; ++i) {
    const Plank &one = m_planks[i], &next = m_planks[i + 1];
    const Vector along = one.position - next.position;
    const float distance = Length(along);
    if (distance <= 0)
      continue;
    const float pull = (distance - one.untilNext) * kStrength + Dot(one.velocity - next.velocity, along) * one.damping / distance;
    const Vector force = along * (pull * m_settings->tension / distance);
    m_forces[i] = m_forces[i] - force;
    m_forces[i + 1] = m_forces[i + 1] + force;
  }
  for (std::size_t i = 0; i < count; ++i) {
    Plank& plank = m_planks[i];
    plank.position = plank.position + plank.velocity * seconds;
    if (plank.mass != 0)
      plank.velocity = plank.velocity + m_forces[i] * (seconds / plank.mass);
  }
}

// ApplyForcesToActors
Vector RopeBridge::Degrees(std::size_t plank) const {
  constexpr float kDegrees = 180 / 3.14159265f;
  float pitch = 0, yaw = 0;
  int ways = 0;
  const auto add = [&](const Vector& way) {
    pitch -= std::atan2(way[1], std::hypot(way[0], way[2]));
    const float angle = std::atan2(way[0], way[2]);
    // The middle of the two angles, and not of their numbers: the original turns a plank around if the bridge leads to smaller z.
    yaw += ways == 0 ? angle : yaw + std::remainder(angle - yaw, 2 * 3.14159265f);
    ++ways;
  };
  if (plank > 0)
    add(m_planks[plank].position - m_planks[plank - 1].position);
  if (plank + 1 < m_planks.size())
    add(m_planks[plank + 1].position - m_planks[plank].position);
  const float part = ways > 0 ? kDegrees / static_cast<float>(ways) : 0;
  return {pitch * part, yaw * part, 0};
}

} // namespace vexxed
