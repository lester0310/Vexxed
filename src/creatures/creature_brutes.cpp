// The kinds that run at Vexx and hit him with their body or an axe: Krunk, Moddax, Yabu Guard and Goo Beast
//
// The rules follow the files with these names of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

// ----- Krunk: charges at him and past him, and skids when it has missed -----

bool Creature::AdvanceKrunk(Context& context) {
  const Prey* const prey = context.prey;
  switch (m_mode) {
  case CreatureMode::Alert:
    if (prey)
      FollowPrey(*prey);
    if (m_isOver)
      Enter(CreatureMode::Approach, context);
    return true;
  case CreatureMode::Approach:
    if (Ignores(prey) || m_isOver) {
      EnterFirst({CreatureMode::Return}, context);
      return true;
    }
    FollowPrey(*prey);
    if (FlatDistance(prey->position, position) < m_settings->attackDistance && std::fabs(AngleTo(prey->position)) < 60 * kRadians)
      Enter(CreatureMode::Attack, context);
    return true;
  case CreatureMode::Attack:
    if (!prey || !prey->canBeHurt || !prey->isThere)
      EnterFirst({CreatureMode::Idle}, context);
    else if (m_isOver) // something is in its way
      Enter(CreatureMode::Recover, context);
    else if (!m_aim || FlatDistance(*m_aim, position) < 0.5f)
      Enter(std::fabs(AngleTo(prey->position)) > 50 * kRadians ? CreatureMode::Recover : CreatureMode::Attack, context);
    return true;
  case CreatureMode::Recover:
    if (m_isOver && Sees(prey) && prey->canBeHurt)
      Enter(CreatureMode::Alert, context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Patrol}, context);
    return true;
  default: return false;
  }
}

// ----- Moddax: stands before him and bites -----

bool Creature::AdvanceModdax(Context& context) {
  if (m_mode != CreatureMode::Attack)
    return false;
  const Prey* const prey = context.prey;
  if (!prey || !prey->isThere) {
    EnterFirst({CreatureMode::Idle}, context);
    return true;
  }
  FollowPrey(*prey);
  if (m_isOver && prey->canBeHurt)
    EnterFirst({CreatureMode::Alert, CreatureMode::Approach}, context);
  else if (m_isOver)
    EnterFirst({CreatureMode::Recover, CreatureMode::Retreat, CreatureMode::Return}, context);
  return true;
}

// ----- Goo Beast: runs after him until it touches him -----

bool Creature::AdvanceGooBeast(Context& context) {
  if (m_mode != CreatureMode::Attack)
    return false;
  const Prey* const prey = context.prey;
  if (Ignores(prey))
    EnterFirst({CreatureMode::Return}, context);
  else if (m_isOver || !IsInReach(context, 1.1f))
    EnterFirst({CreatureMode::Approach}, context);
  else
    FollowPrey(*prey);
  return true;
}

// ----- The small ones that come out of a Goo Beast: CMiniGooBeast -----

bool Creature::AdvanceSmallGoo(Context& context) {
  m_age += kStep;
  if (m_age < m_settings->growsAfter || m_mode == CreatureMode::Die)
    return false;
  context.events.push_back({Event::Kind::Grows});
  context.events.push_back({Event::Kind::Gone});
  m_isGone = true;
  return true;
}

// ----- Yabu Guard: guards itself with its axe, and has two ways to strike with it -----

void Creature::RestGuard(Context& context) { // EnterRecoverOrNextBestMode
  if (Happens(context.random, 0.3f))
    return EnterFirst({CreatureMode::Recover}, context);
  Calm(0.5f);
  EnterFirst({CreatureMode::Idle}, context);
}

bool Creature::AdvanceGuard(Context& context) {
  const Prey* const prey = context.prey;
  const bool strikes = m_mode == CreatureMode::Attack || m_mode == CreatureMode::SwingAxe || m_mode == CreatureMode::PullAxe;
  constexpr float kSeesWithin = 4;
  if (!strikes && !IsStunned() && m_mode != CreatureMode::Die && SeesAttack(context, kSeesWithin)) {
    Enter(CreatureMode::Evade, context);
    return true;
  }
  switch (m_mode) {
  case CreatureMode::Idle:
    if (prey && m_ignoring > 0)
      FollowPrey(*prey);
    return false;
  case CreatureMode::Attack:
    if (m_isOver && prey && !prey->canBeHurt) {
      Calm(2);
      EnterFirst({CreatureMode::Idle}, context);
    } else if (m_isOver) {
      RestGuard(context);
    }
    return true;
  case CreatureMode::SwingAxe: // the axe stays in the ground for a moment
    if (m_modeTime >= (m_clip ? m_clip->length / m_clip->speed : 0) + m_settings->axeWait)
      EnterFirst({CreatureMode::PullAxe}, context);
    return true;
  case CreatureMode::PullAxe:
    if (m_isOver && prey && !prey->canBeHurt)
      RestGuard(context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Approach}, context);
    return true;
  case CreatureMode::Evade:
    if (prey)
      FollowPrey(*prey);
    if (m_isOver)
      EnterFirst({Ignores(prey) ? CreatureMode::Return : CreatureMode::Approach}, context);
    return true;
  case CreatureMode::Stunned:
    if (m_modeTime > 0.5f)
      Enter(health <= 0 ? CreatureMode::Die : CreatureMode::Evade, context);
    return true;
  case CreatureMode::Recover:
    if (prey)
      FollowPrey(*prey);
    return false;
  default: return false;
  }
}

// ----- Boulder Dasher: it rolls to him, jumps, and lies on its back afterwards -----

bool Creature::AdvanceDasher(Context& context) {
  const Prey* const prey = context.prey;
  switch (m_mode) {
  case CreatureMode::Approach:
    if (!prey || Ignores(prey) || m_isOver)
      EnterFirst({CreatureMode::Return}, context);
    else if (m_aim = prey->position; Length(prey->position - position) < m_settings->attackDistance)
      Enter(CreatureMode::ReadyToJump, context);
    return true;
  case CreatureMode::ReadyToJump:
    m_aim.reset();
    if (m_isOver) {
      Enter(CreatureMode::Attack, context);
      // To where he is now, at the same height
      const float gravity = kGravity * m_settings->gravity, up = std::sqrt(2 * gravity * m_settings->leapHeight);
      const Vector way = prey ? Flat(prey->position - position) : Vector{};
      velocity = way * (gravity / (2 * up)) + Vector{0, up, 0};
      m_isLeaping = true;
      onGround = false;
    }
    return true;
  case CreatureMode::Attack:
    if (prey)
      m_aim = prey->position;
    if (onGround && m_modeTime > 0.1f) {
      velocity = {};
      Enter(CreatureMode::HitGround, context); // the links of this mode hurt him, if he stands on the ground
    }
    return true;
  case CreatureMode::HitGround:
  case CreatureMode::Uncurl:
    m_aim.reset();
    if (m_mode == CreatureMode::HitGround && m_modeTime > 0.1f)
      Enter(CreatureMode::Uncurl, context);
    else if (m_mode == CreatureMode::Uncurl && m_isOver)
      Enter(CreatureMode::Stunned, context);
    return true;
  case CreatureMode::Recover:
    if (m_isOver) {
      Calm(Draw(context.random, m_settings->ignore));
      EnterFirst({CreatureMode::Patrol}, context);
    }
    return true;
  default: return false;
  }
}

} // namespace vexxed
