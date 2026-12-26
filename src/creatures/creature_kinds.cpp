// What each kind of creature does in its own way. See creature.cpp for what all of them have in common.
//
// The rules follow ShadowMinion.cpp and Flemblossom.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kPi = 3.14159265f, kRadians = kPi / 180;

Vector Flat(const Vector& v) { return {v[0], 0, v[2]}; }
float FlatDistance(const Vector& a, const Vector& b) { return Length(Flat(a - b)); }

// What a Shadow Minion holds: the values of its counter
enum MinionTool { kNothing, kSword, kOtherSword, kTorch, kMace, kStar };

} // namespace

CreatureMode Creature::OwnMode(CreatureMode mode, Context& context) const {
  if (m_settings->species == Species::ShadowMinion) {
    switch (mode) {
    case CreatureMode::Attack:
      if (context.prey && !context.prey->canBeHurt)
        return CreatureMode::IdleAttack;
      return m_tool == kStar ? CreatureMode::Throw : m_tool == kTorch || m_tool == kMace ? CreatureMode::SwingHigh : CreatureMode::SwingLow;
    case CreatureMode::Recover: return CreatureMode::Evade;
    default: break;
    }
  }
  return mode;
}

void Creature::EnterOwn(Context& context) {
  if (m_settings->species == Species::ShadowMinion && m_mode == CreatureMode::Evade && context.prey)
    FollowPrey(*context.prey);
}

bool Creature::AdvanceOwn(Context& context) {
  switch (m_settings->species) {
  case Species::ShadowMinion: return AdvanceMinion(context);
  case Species::Flemblossom1:
  case Species::Flemblossom2: return AdvanceFlemblossom(context);
  default: return false;
  }
}

bool Creature::TurnsNow() const {
  switch (m_settings->species) {
  case Species::Podling:
  case Species::Hulk: return m_mode != CreatureMode::Attack;
  case Species::ShadowMinion: return m_mode != CreatureMode::SwingLow && m_mode != CreatureMode::SwingHigh;
  default: return true;
  }
}

bool Creature::IsGuarding() const { return m_settings->species == Species::ShadowMinion && m_mode == CreatureMode::Evade; }

// The touch of a Podling or a Hulk does nothing: their animations strike. The Puggle must run at him.
bool Creature::HurtsByTouch() const {
  switch (m_settings->species) {
  case Species::Flymbee: return true;
  case Species::Puggle: return m_mode == CreatureMode::Attack || m_mode == CreatureMode::Charge;
  default: return false;
  }
}

bool Creature::HasFreeWay(const Context& context, const Vector& to) const {
  return !context.world || !context.world->FindHit(position, to - position, 0);
}

// TargetIsWithinAttackRange
bool Creature::IsInReach(const Context& context, float factor) const {
  const Vector place = context.prey->position;
  float reach = m_settings->attackDistance;
  if (m_settings->species == Species::ShadowMinion) {
    reach = m_tool == kStar ? 7.0f : m_tool == kTorch ? 2.0f : 2.5f;
    if (std::fabs(AngleTo(place)) > 30 * kRadians || (m_tool == kStar && !HasFreeWay(context, place)))
      return false;
  }
  return FlatDistance(place, position) <= reach * factor;
}

// DetectPlayerAttack
bool Creature::SeesAttack(const Context& context) {
  const Prey* const prey = context.prey;
  if (!prey || prey->attack == 0 || prey->attack == m_seenAttack)
    return false;
  const float reach = m_settings->evadeDistance > 0 ? m_settings->evadeDistance : m_settings->attackDistance > 0 ? m_settings->attackDistance : 2;
  if (FlatDistance(prey->position, position) > reach || std::fabs(AngleTo(prey->position)) > 80 * kRadians)
    return false;
  m_seenAttack = prey->attack;
  return Happens(context.random, m_settings->evadeChance);
}

// ----- Shadow Minion: it guards itself with its shield, and strikes with what it holds -----

bool Creature::AdvanceMinion(Context& context) {
  const Prey* const prey = context.prey;
  const bool attacks = m_mode == CreatureMode::SwingLow || m_mode == CreatureMode::SwingHigh || m_mode == CreatureMode::Throw;
  if (!attacks && m_mode != CreatureMode::Evade && !IsStunned() && m_mode != CreatureMode::Die && SeesAttack(context)) {
    Enter(CreatureMode::Evade, context);
    return true;
  }
  switch (m_mode) {
  case CreatureMode::Idle:
    if (!m_isOver || Sees(prey))
      return false;
    Enter(Happens(context.random, 0.2f) ? CreatureMode::Idle : CreatureMode::IdleLook, context);
    return true;
  case CreatureMode::IdleLook:
    if (Sees(prey))
      Notice(context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Patrol}, context);
    return true;
  case CreatureMode::SwingLow:
  case CreatureMode::SwingHigh:
  case CreatureMode::Throw:
    if (prey && m_mode == CreatureMode::Throw)
      FollowPrey(*prey);
    if (m_isOver)
      Enter(prey && !prey->canBeHurt ? CreatureMode::Taunt : CreatureMode::Evade, context);
    return true;
  case CreatureMode::Evade:
    if (prey)
      FollowPrey(*prey);
    if (!m_isOver)
      return true;
    if (!prey || Ignores(prey))
      EnterFirst({CreatureMode::Return}, context);
    else if (!prey->canBeHurt || IsInReach(context))
      EnterFirst({CreatureMode::Attack}, context);
    else
      EnterFirst({CreatureMode::Approach}, context);
    return true;
  case CreatureMode::IdleAttack: // it waits until he can be hurt again
    if (prey)
      FollowPrey(*prey);
    if (!prey || prey->canBeHurt)
      EnterFirst({Sees(prey) ? CreatureMode::Approach : CreatureMode::Patrol}, context);
    return true;
  default: return false;
  }
}

// ----- Flemblossoms: plants that spit at him. What they spit comes from the links of their animation. -----

bool Creature::AdvanceFlemblossom(Context& context) {
  if (m_mode != CreatureMode::Idle && m_mode != CreatureMode::Attack)
    return false;
  constexpr float kHighest = 5;
  const Prey* const prey = context.prey;
  bool canAttack = Sees(prey) && prey->canBeHurt && IsInReach(context);
  if (m_settings->species == Species::Flemblossom1) {
    canAttack = canAttack && prey->position[1] - position[1] < kHighest;
  } else {
    const bool isInFront = prey && std::fabs(std::remainder(AngleTo(prey->position) + yaw - m_homeYaw, 2 * kPi)) < m_settings->turnsWithin / 2 * kRadians;
    canAttack = canAttack && isInFront;
    if (isInFront && Sees(prey))
      m_aim = prey->position;
    else
      m_aim.reset();
  }
  if (m_mode == CreatureMode::Attack && ((prey && !prey->canBeHurt) || (m_isOver && !canAttack)))
    Enter(CreatureMode::Idle, context);
  else if (canAttack && (m_mode == CreatureMode::Idle || m_isOver))
    Enter(CreatureMode::Attack, context);
  return true;
}

} // namespace vexxed
