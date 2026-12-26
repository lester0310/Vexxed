// Flopper: it follows Vexx below the ground, and only a small hill is seen of it. Then it dives at him out of the ground, or
// comes up right under him.
//
// The rules follow Flopper.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"
#include "flying_things.hpp"

#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

void Creature::EnterFlopper() {
  switch (m_mode) {
  case CreatureMode::Dive:
  case CreatureMode::Bump:
  case CreatureMode::LookAround:
  case CreatureMode::Jump:
  case CreatureMode::StunnedHigh:
  case CreatureMode::Die: break;
  default: m_isHidden = true; break; // in the ground
  }
  pitch = 0;
}

bool Creature::AdvanceFlopper(Context& context) {
  const Prey* const prey = context.prey;
  const auto digIn = [&] {
    Event event{Event::Kind::Says};
    event.name = "HitGroundParticleSpawn";
    context.events.push_back(event);
    velocity = {};
    Calm(Draw(context.random, m_settings->ignore));
    Enter(CreatureMode::HoldPosition, context);
  };
  switch (m_mode) {
  case CreatureMode::Attack: {
    if (!prey || !prey->isThere || prey->isInWater || IsOutside(prey->position, m_settings->leash)) {
      EnterFirst({CreatureMode::Return}, context);
      return true;
    }
    m_aim = prey->position;
    const Vector way = prey->position - Vector{0, 0.62f, 0} - position; // his soles
    if (m_ignoring > 0 || !prey->canBeHurt || std::fabs(way[1]) > m_settings->leapHeight)
      return true;
    constexpr float kUnderHim = 0.4f, kNear = 1.6f, kAhead = 22.5f * kRadians, kTime = 0.75f;
    const float farthest = m_settings->leapDistance, nearest = std::sqrt(std::max(farthest * farthest - 0.5f, 0.0f)), distance = Length(way);
    if (FlatDistance(prey->position, position) <= kUnderHim) {
      Enter(CreatureMode::Bump, context);
    } else if (distance <= farthest && distance >= nearest && std::fabs(AngleTo(prey->position)) < kAhead) {
      yaw += AngleTo(prey->position);
      Enter(CreatureMode::Dive, context);
      velocity = SpeedToReach(prey->position - position, kTime, kGravity * m_settings->gravity);
      m_aim.reset();
      m_isLeaping = true;
      onGround = false;
    } else if (distance < kNear && std::fabs(AngleTo(prey->position)) > 60 * kRadians) { // it would only go around him
      EnterFirst({CreatureMode::Patrol}, context);
      Calm(0.5f);
    }
    return true;
  }
  case CreatureMode::Dive:
    pitch = std::atan2(velocity[1], Length(Flat(velocity)));
    if (onGround && m_modeTime > 0.1f)
      digIn();
    return true;
  case CreatureMode::Bump:
    if (m_isOver)
      EnterFirst({CreatureMode::LookAround}, context);
    return true;
  case CreatureMode::LookAround:
    if (m_isOver)
      EnterFirst({CreatureMode::Jump}, context);
    return true;
  case CreatureMode::Jump:
    if (m_isOver)
      digIn();
    return true;
  case CreatureMode::HoldPosition: {
    constexpr float kFar = 5;
    if (!prey || prey->canBeHurt || Length(prey->position - position) > kFar)
      EnterFirst({CreatureMode::Attack}, context);
    return true;
  }
  default: return false;
  }
}

} // namespace vexxed
