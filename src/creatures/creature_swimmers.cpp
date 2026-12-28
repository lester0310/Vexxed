// Shark: it swims around, and bites Vexx when he is in the water with it.
//
// The rules follow Shark.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

bool Creature::AdvanceShark(Context& context) {
  constexpr float kArrived = 1.5f;
  const Prey* const prey = context.prey;
  const bool follows = prey && !Ignores(prey);
  const auto patrol = [&] {
    m_aim = PlaceToPatrol(context.random);
    (*m_aim)[1] += Draw(context.random, -1, 1) * m_settings->patrolHeight.At(m_excitement);
  };
  switch (m_mode) {
  case CreatureMode::Attack:
    if (!follows || m_isOver)
      Enter(CreatureMode::Patrol, context);
    else
      FollowPrey(*prey);
    return true;
  case CreatureMode::Recover:
    m_excitement = 1;
    if (m_isOver)
      Enter(CreatureMode::Patrol, context);
    return true;
  case CreatureMode::Die: // nothing is left of it but the effect of its links
    if (m_hasDied && !m_isGone) {
      m_isGone = true;
      context.events.push_back({Event::Kind::Gone});
    }
    return true;
  default:
    if (follows && prey->canBeHurt && Sees(prey))
      Enter(CreatureMode::Attack, context);
    else if (m_mode != CreatureMode::Patrol)
      Enter(CreatureMode::Patrol, context);
    else if (!m_aim || m_modeTime < kStep * 1.5f || Length(*m_aim - position) < kArrived || m_wasStopped)
      patrol();
    m_wasStopped = false;
    return true;
  }
}

// After a bite. It comes back later.
void Creature::SwimOn(Context& context) {
  constexpr float kBeyond = 15;
  Calm(Draw(context.random, m_settings->ignore));
  Enter(CreatureMode::Recover, context);
  m_aim = position + Forward() * kBeyond;
}

void Creature::PitchToAim() {
  if (!m_aim)
    return;
  const float up = std::fabs(m_settings->maxUpPitch) * kRadians, down = std::fabs(m_settings->maxDownPitch) * kRadians;
  const Vector way = *m_aim - position;
  const float wanted = std::clamp(std::atan2(way[1], Length(Flat(way))), -down, up);
  const float most = m_settings->pitchSpeed.At(m_excitement) * kRadians * kStep;
  pitch = std::clamp(pitch + std::clamp(wanted - pitch, -most, most), -down, up);
}

// It never leaves the water.
Vector Creature::StayInWater(const SolidWorld& world, Vector movement) const {
  const Vector top = Middle() + Vector{0, m_settings->radius * 0.6f, 0};
  if (movement[1] > 0 && !world.FindWater(top + movement))
    movement[1] = 0;
  if (world.FindWater(Middle()) && !world.FindWater(Middle() + movement))
    return {};
  return movement;
}

} // namespace vexxed
