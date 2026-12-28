// HobbleTrod: it stays a few meters away from Vexx and holds him with lightning, so that he can hardly move
//
// The rules follow HobbleTrod.cpp of Vexx Decompiled. docs/notes/creatures.md describes them, and Play::Hold the other side.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <cmath>
#include <string_view>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

Creature::Event Says(std::string_view name) {
  Creature::Event event{Creature::Event::Kind::Says};
  event.name = name;
  return event;
}

} // namespace

void Creature::LetGo(Context& context) {
  if (!IsHolding())
    return;
  m_heldFor = -1;
  context.events.push_back(Says("DetachFromPlayer"));
}

// It takes hold of him, or lets him go. True if it does something else from now on.
bool Creature::HoldPrey(Context& context) {
  constexpr float kReach = 4, kLosesBeyond = 10, kSafeTime = 1;
  const Prey* const prey = context.prey;
  const bool canHold = prey && prey->isThere && !prey->isInWater;
  const float distance = prey ? Length(prey->position - position) : 0;
  if (!IsHolding()) {
    if (!canHold || m_mode == CreatureMode::StunnedFar || m_ignoring > 0 || distance * distance >= m_settings->scale * kReach * kReach)
      return false;
    m_heldFor = 0;
    m_isTired = false;
    context.events.push_back(Says("AttachToPlayer"));
    Enter(CreatureMode::Idle, context);
    return true;
  }
  m_heldFor += kStep;
  if (canHold && prey->breaksFree) { // that throws it back
    const Vector away = Direction(Flat(position - prey->position), Forward() * -1);
    velocity = away * m_settings->recoilsBack + Vector{0, m_settings->recoilsUp, 0};
    onGround = false;
    LetGo(context);
    Enter(CreatureMode::StunnedFar, context);
    return true;
  }
  const Vector from = position + Vector{0, 0.5f, 0};
  const bool isBetween = m_heldFor > kSafeTime && canHold && context.world->FindHit(from, prey->position - position, 0);
  if (canHold && distance <= kLosesBeyond && !isBetween)
    return false;
  LetGo(context);
  Enter(CreatureMode::Idle, context);
  return true;
}

bool Creature::AdvanceHobbleTrod(Context& context) {
  constexpr float kTooNear = 3, kSafe = 4, kTooFar = 5;
  if (m_mode == CreatureMode::Die)
    return false;
  if (!m_isTired) // only after he has freed himself, or was hit, it leaves him alone for a while
    m_ignoring = 0;
  if (HoldPrey(context))
    return true;
  const Prey* const prey = context.prey;
  const float distance = prey ? FlatDistance(prey->position, position) : 0;
  const auto isAtEdge = [&] { return IsAtCliff(*context.world, Forward() * -1); }; // behind it
  switch (m_mode) {
  case CreatureMode::StunnedFar:
    if (onGround && m_isOver) {
      m_isTired = true;
      Calm(Draw(context.random, m_settings->ignore));
      Enter(health > 0 ? CreatureMode::Idle : CreatureMode::Die, context);
    }
    return true;
  case CreatureMode::Evade:
    if (!prey || !prey->isThere)
      Enter(CreatureMode::Idle, context);
    else if (m_aim = prey->position; m_clipEnded || isAtEdge())
      Enter(distance > kSafe || isAtEdge() ? CreatureMode::Idle : CreatureMode::Evade, context);
    return true;
  case CreatureMode::Approach:
    if (prey)
      m_aim = prey->position;
    if (m_clipEnded)
      Enter(!prey || distance < kSafe || (!IsHolding() && Ignores(prey)) ? CreatureMode::Idle : CreatureMode::Approach, context);
    return true;
  case CreatureMode::TurnAway: return false;
  case CreatureMode::Idle:
    if (!prey || !prey->isThere) {
      m_aim.reset();
      return true;
    }
    m_aim = prey->position; // it looks at him
    if (m_ignoring > 0 || (!IsHolding() && Ignores(prey)))
      return true;
    if (distance > kTooFar && !IsAtCliff(*context.world, Forward()))
      Enter(CreatureMode::Approach, context);
    else if (distance < kTooNear && !isAtEdge())
      Enter(CreatureMode::Evade, context);
    return true;
  default: Enter(CreatureMode::Idle, context); return true;
  }
}

} // namespace vexxed
