// What each kind of creature does in its own way: first the choice between them, then those that do not fit elsewhere. See creature.cpp for
// what all of them have in common.
//
// The rules follow ShadowMinion.cpp, Flemblossom.cpp and ShadowCreep.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"
#include "flying_things.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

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
  if (m_settings->species == Species::TikTok && (mode == CreatureMode::Alert || mode == CreatureMode::Approach))
    return CreatureMode::Ignite;
  if (m_settings->species == Species::Snuffle && mode == CreatureMode::Attack)
    return Happens(context.random, 0.5f) ? CreatureMode::Blow : CreatureMode::Suck;
  if (m_settings->species == Species::Krunk && mode == CreatureMode::Recover) // it skids only after a charge
    return CreatureMode::Idle;
  if (m_settings->species == Species::YabuGuard && mode == CreatureMode::Attack && Happens(context.random, m_settings->swingChance))
    return CreatureMode::SwingAxe;
  return mode;
}

void Creature::EnterOwn(CreatureMode before, Context& context) {
  if (IsGhost())
    EnterGhost(before, context);
  if (m_settings->species == Species::Flopper)
    EnterFlopper();
  if (m_settings->species == Species::Sumo)
    EnterSumo(context);
  if (IsMummy())
    EnterMummy(before, context);
  if (IsYabu())
    EnterYabu(context);
  if (IsServant())
    EnterServant(context);
  if (IsMonster())
    EnterMonster(before, context);
  if (IsLastYabu())
    EnterLastYabu(context);
  if (m_mode == CreatureMode::Die)
    LetGo(context);
  if (m_settings->species == Species::Krunk && m_mode == CreatureMode::Attack && context.prey) { // it runs past him
    constexpr float kBeyond = 3.5f;
    const Vector to = context.prey->position;
    m_aim = to + Direction(Flat(to - position), Forward()) * kBeyond;
  }
  if (m_settings->species == Species::ShadowMinion && m_mode == CreatureMode::Evade && context.prey)
    FollowPrey(*context.prey);
}

bool Creature::AdvanceOwn(Context& context) {
  switch (m_settings->species) {
  case Species::ShadowMinion: return AdvanceMinion(context);
  case Species::Flemblossom1:
  case Species::Flemblossom2: return AdvanceFlemblossom(context);
  case Species::ShadowCreep:
  case Species::ShadowWraith: return AdvanceCreep(context);
  case Species::Krunk: return AdvanceKrunk(context);
  case Species::Whisper:
  case Species::Snicker: return AdvanceGhost(context);
  case Species::HobbleTrod: return AdvanceHobbleTrod(context);
  case Species::Flopper: return AdvanceFlopper(context);
  case Species::Sliph: return AdvanceSliph(context);
  case Species::Shark: return AdvanceShark(context);
  case Species::BoulderDasher: return AdvanceDasher(context);
  case Species::Rex: return AdvanceDog(context);
  case Species::Sumo: return AdvanceSumo(context);
  case Species::Mummy: return AdvanceMummy(context);
  case Species::Yabu: return AdvanceYabu(context);
  case Species::YabuMonster: return AdvanceMonster(context);
  case Species::LastYabu: return AdvanceLastYabu(context);
  case Species::YabuWraith:
  case Species::YabuWraith2: return AdvanceServant(context);
  case Species::BlastBug: return AdvanceBug(context);
  case Species::Moddax: return AdvanceModdax(context);
  case Species::YabuGuard: return AdvanceGuard(context);
  case Species::GooBeast: return AdvanceGooBeast(context);
  case Species::MiniGooBeast: return AdvanceSmallGoo(context);
  case Species::Flymbee: return AdvanceFlymbee(context);
  case Species::TikTok: return AdvanceTikTok(context);
  case Species::Snuffle: return AdvanceSnuffle(context);
  default: return false;
  }
}

// CFlymbee: it comes when Vexx does not look at it. If he does, it goes around him, but at most twice.
bool Creature::AdvanceFlymbee(Context& context) {
  const Prey* const prey = context.prey;
  const bool canFollow = prey && !Ignores(prey);
  const auto isSeen = [&] {
    constexpr float kLooks = 0.70710678f; // the cosine of 45 degrees
    return Dot(Direction(Flat(position - prey->position), {}), {-std::sin(prey->yaw), 0, -std::cos(prey->yaw)}) > kLooks;
  };
  const auto attack = [&] { // EnterAttackOrNextBestMode
    if (prey->canBeHurt)
      return EnterFirst({IsInReach(context) ? CreatureMode::Attack : CreatureMode::Approach}, context);
    if (m_settings->Can(CreatureMode::Taunt))
      return Enter(CreatureMode::Taunt, context);
    Calm(2);
    EnterFirst({CreatureMode::Idle}, context);
  };
  const auto circle = [&](int count) {
    Enter(CreatureMode::Flank, context);
    m_circles = count;
  };
  switch (m_mode) {
  case CreatureMode::Approach: {
    if (!canFollow) {
      EnterFirst({CreatureMode::Patrol, CreatureMode::Return}, context);
      return true;
    }
    FollowPrey(*prey);
    if (!IsInReach(context))
      return true;
    constexpr float kLonger = 1;
    const bool isReady = m_circles == 0 || m_modeTime > kLonger; // it has just gone around him
    if (isSeen()) {
      if (isReady)
        circle(1);
    } else if (isReady && Happens(context.random, 0.5f)) {
      circle(1);
      m_attacksNext = true;
    } else {
      attack();
    }
    return true;
  }
  case CreatureMode::Flank:
    if (!canFollow || !m_isOver)
      return false;
    if (std::exchange(m_attacksNext, false))
      attack();
    else if (m_circles <= 1 && isSeen())
      circle(2);
    else if (IsInReach(context))
      attack();
    else
      Enter(CreatureMode::Approach, context);
    return true;
  case CreatureMode::Evade: { // back and up, until it is high enough
    constexpr float kHigher = 3.25f, kFast = 5;
    if (!canFollow)
      return false;
    if (m_isOver)
      Enter(CreatureMode::Approach, context);
    else if (!prey->canBeHurt && m_settings->Can(CreatureMode::Taunt))
      Enter(CreatureMode::Taunt, context);
    else if (m_aim && std::fabs(position[1] - prey->position[1]) < kHigher)
      velocity = Forward() * -kFast + Vector{0, kFast, 0};
    else {
      velocity = {};
      m_aim.reset();
    }
    return true;
  }
  case CreatureMode::Attack:
    if (prey && !Ignores(prey))
      FollowPrey(*prey);
    if (m_hasHit)
      Calm(Draw(context.random, m_settings->ignore));
    if (m_isOver)
      EnterFirst({CreatureMode::Patrol}, context);
    return true;
  default: return false;
  }
}

bool Creature::TurnsNow() const {
  switch (m_settings->species) {
  case Species::Podling:
  case Species::Flymbee:
  case Species::Hulk:
  case Species::ShadowWraith:
  case Species::YabuWraith:
  case Species::YabuWraith2: return m_mode != CreatureMode::Attack;
  case Species::ShadowCreep: return m_mode != CreatureMode::Attack && !m_looksAway;
  case Species::ShadowMinion: return m_mode != CreatureMode::SwingLow && m_mode != CreatureMode::SwingHigh;
  case Species::Krunk: return m_mode != CreatureMode::Recover;
  case Species::Moddax: return m_mode != CreatureMode::Attack; // MovesTowardsTargetDuringAttack: it bites where it looked
  case Species::Sliph: return m_mode == CreatureMode::Idle || m_mode == CreatureMode::ComeOut;
  case Species::Sumo: return false; // see AdvanceSumo
  case Species::Mummy: return !IsRolling(); // see RollOn
  case Species::YabuGuard: return m_mode != CreatureMode::Attack && m_mode != CreatureMode::SwingAxe && m_mode != CreatureMode::PullAxe;
  default: return true;
  }
}

bool Creature::MovesNow() const {
  switch (m_settings->species) {
  case Species::Flymbee: return m_mode != CreatureMode::Attack;
  case Species::Krunk: return m_mode != CreatureMode::Alert && m_mode != CreatureMode::Recover;
  case Species::HobbleTrod: return m_mode != CreatureMode::Evade;
  case Species::YabuMonster: return m_mode == CreatureMode::Approach;
  case Species::Mummy: return false; // only its animations move it
  // MovesOnlyWhenSet: without the flag to find ways, too. Otherwise the evil Fuegores run twice as fast as Vexx at night.
  case Species::Podling:
  case Species::BoulderDasher: return m_settings->usesWays;
  case Species::Flopper: return m_isHidden && m_mode != CreatureMode::HoldPosition;
  case Species::BlastBug: return m_mode != CreatureMode::Flank && m_mode != CreatureMode::Attack;
  case Species::Moddax: return m_mode != CreatureMode::Alert && m_mode != CreatureMode::Attack;
  case Species::GooBeast:
  case Species::Whisper:
  case Species::Snicker: return m_mode != CreatureMode::Alert;
  case Species::Snuffle: return !IsBlowing();
  case Species::Sumo: return m_mode == CreatureMode::Approach || m_mode == CreatureMode::Patrol || m_mode == CreatureMode::Return || m_mode == CreatureMode::Attack;
  default: return true;
  }
}

// PlayerBounceOffOfHeadEffect is in CCreature::HandleCollisionWithPlayer. Those that replace that function have no such head: the
// Shadow Wraiths and Creeps, the Flopper, the TikTok and the ghosts; the Krunk in its attack and the Yabu Guard behind its axe.
bool Creature::HasHeadToJumpOn() const {
  switch (m_settings->species) {
  case Species::ShadowWraith:
  case Species::ShadowCreep:
  case Species::YabuWraith:
  case Species::YabuWraith2:
  case Species::Flopper:
  case Species::TikTok: return false;
  case Species::Krunk: return m_mode != CreatureMode::Attack;
  case Species::YabuGuard: return m_mode != CreatureMode::Evade;
  default: return !IsGhost() && !m_settings->swims;
  }
}

bool Creature::StaysCalm() const {
  if (m_settings->species == Species::Snicker)
    return m_mode != CreatureMode::Attack && m_mode != CreatureMode::FadeAway;
  if (m_settings->species == Species::Rex)
    return m_mode != CreatureMode::Run;
  if (m_settings->species == Species::TikTok)
    return m_mode != CreatureMode::Attack;
  return m_settings->species == Species::Krunk && m_mode != CreatureMode::Alert && m_mode != CreatureMode::Approach && m_mode != CreatureMode::Attack;
}

bool Creature::IsGuarding() const {
  if (m_settings->species == Species::TikTok)
    return m_mode != CreatureMode::Recover && health > 0;
  return m_mode == CreatureMode::Evade && (m_settings->species == Species::ShadowMinion || m_settings->species == Species::YabuGuard);
}

// The touch of a Podling or a Hulk does nothing: their animations strike. The Puggle must run at him.
bool Creature::HurtsByTouch(const Prey& prey) const {
  switch (m_settings->species) {
  case Species::Flymbee: // CCreature::BounceAndDamagePlayerOnCollision, which neither of them replaces: only in its attack
  case Species::Shark: return m_mode == CreatureMode::Attack;
  case Species::Whisper:
  case Species::Snicker: return IsDangerousGhost();
  case Species::Flopper: return m_mode == CreatureMode::Dive || (m_mode == CreatureMode::Bump && m_modeTime > 0.15f);
  case Species::BlastBug: return !IsStunned() && Dot(Direction(Flat(prey.position - position), Forward()), Forward()) > 0;
  case Species::Puggle: return m_mode == CreatureMode::Attack || m_mode == CreatureMode::Charge;
  case Species::ShadowCreep:
  case Species::ShadowWraith:
  case Species::YabuWraith:
  case Species::Moddax:
  case Species::GooBeast: return m_mode == CreatureMode::Attack;
  case Species::BoulderDasher: return m_mode == CreatureMode::HitGround;
  case Species::TikTok: return m_mode == CreatureMode::Attack;
  case Species::Snuffle: return IsBlowing();
  case Species::Krunk: return m_mode == CreatureMode::Attack && Dot(Direction(Flat(prey.position - position), Forward()), Forward()) >= 0.7f;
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
  if (m_settings->species == Species::YabuGuard && std::fabs(AngleTo(place)) > 30 * kRadians)
    return false;
  return FlatDistance(place, position) <= reach * factor;
}

// DetectPlayerAttack
bool Creature::SeesAttack(const Context& context, float reach) {
  const Prey* const prey = context.prey;
  if (!prey || prey->attack == 0 || prey->attack == m_seenAttack)
    return false;
  if (FlatDistance(prey->position, position) > reach || std::fabs(AngleTo(prey->position)) > 80 * kRadians)
    return false;
  m_seenAttack = prey->attack;
  return Happens(context.random, m_settings->evadeChance);
}

// ----- Shadow Minion: it guards itself with its shield, and strikes with what it holds -----

bool Creature::AdvanceMinion(Context& context) {
  const Prey* const prey = context.prey;
  const bool attacks = m_mode == CreatureMode::SwingLow || m_mode == CreatureMode::SwingHigh || m_mode == CreatureMode::Throw;
  if (!attacks && m_mode != CreatureMode::Evade && !IsStunned() && m_mode != CreatureMode::Die &&
      SeesAttack(context, m_settings->evadeDistance > 0 ? m_settings->evadeDistance : m_settings->attackDistance > 0 ? m_settings->attackDistance : 2)) {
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

// ----- Shadow Creep and Shadow Wraith: they leap at him. A creep only dares it behind his back; else it hides in the ground. -----

bool Creature::LeapsAtPrey() const {
  const Species kind = m_settings->species;
  return kind == Species::ShadowCreep || kind == Species::ShadowWraith || kind == Species::YabuWraith || kind == Species::YabuWraith2;
}

// AttemptToAttackActor
bool Creature::LeapAtPrey(Context& context) {
  constexpr float kTime = 0.65f, kFlat = 2; // it does not leap up or down to him
  const Vector to = context.prey->position;
  if (FlatDistance(to, position) > m_settings->leapDistance || std::fabs(AngleTo(to)) > 22.5f * kRadians)
    return false;
  Enter(CreatureMode::Attack, context);
  Vector way = to - position;
  if (std::fabs(way[1]) > kFlat)
    way[1] = m_settings->leapHeight;
  velocity = SpeedToReach(way, kTime, kGravity * m_settings->gravity);
  m_aim.reset();
  m_isLeaping = true;
  onGround = false;
  return true;
}

void Creature::LandLeap(Context& context) {
  velocity = {};
  const Prey* const prey = context.prey;
  const bool isCreep = m_settings->species == Species::ShadowCreep;
  if (!prey || !prey->canBeHurt || !prey->isThere) { // it has hit him
    m_looksAway = isCreep; // until it has hidden
    Calm(Draw(context.random, m_settings->ignore));
    return EnterFirst({isCreep ? CreatureMode::Idle : CreatureMode::Patrol}, context);
  }
  if (isCreep && std::fabs(AngleTo(prey->position)) <= 120 * kRadians) {
    constexpr float kNear = 3;
    if (FlatDistance(prey->position, position) > kNear)
      return Enter(CreatureMode::Approach, context); // its settings give no time for this, but the original does it
    Calm(1.5f);
    return EnterFirst({CreatureMode::Sink}, context);
  }
  EnterFirst({CreatureMode::Recover, CreatureMode::Approach}, context);
}

bool Creature::AdvanceCreep(Context& context) {
  const Prey* const prey = context.prey;
  const bool isCreep = m_settings->species == Species::ShadowCreep;
  if (m_mode == CreatureMode::Attack) {
    // CBaseShadowWraith::AdvanceAttackMode: its body follows the curve of the leap
    const float flat = Length(Flat(velocity)), before = velocity[1] + kGravity * m_settings->gravity * kStep;
    if (m_isLeaping && !onGround)
      pitch += std::clamp(std::atan2(velocity[1], flat) - std::atan2(before, flat), -kStep, kStep);
    if (onGround && m_modeTime > 0.1f)
      LandLeap(context);
    return true;
  }
  if (!prey || (!isCreep && m_mode != CreatureMode::Approach))
    return false;
  constexpr float kHideWithin = 5, kReappearBeyond = 6;
  const Vector ahead = {-std::sin(prey->yaw), 0, -std::cos(prey->yaw)};
  const bool isBehind = Dot(Direction(Flat(prey->position - position), ahead), ahead) >= 0.5f;
  const bool dares = isBehind && Sees(prey);
  const float distance = FlatDistance(prey->position, position);
  const bool mustHide = m_ignoring > 0 || (distance < kHideWithin && !isBehind);
  switch (m_mode) {
  case CreatureMode::Approach:
    if (IsOutside(position, m_settings->patrol) && Ignores(prey)) {
      EnterFirst({CreatureMode::Return}, context);
    } else if (!prey->canBeHurt || !prey->isThere) {
      EnterFirst({isCreep ? CreatureMode::Idle : CreatureMode::Patrol}, context);
    } else if (isCreep && !isBehind) { // he looks: it becomes slower, and sinks
      if (m_clipSpeed <= 0 || distance < kReappearBeyond)
        return Enter(CreatureMode::Sink, context), true;
      m_clipSpeed = std::max(m_clipSpeed - 0.015f, 0.0f);
      m_aim.reset();
    } else {
      m_clipSpeed = 1;
      m_aim = prey->position;
      LeapAtPrey(context);
    }
    return true;
  case CreatureMode::Idle:
    m_aim = prey->position;
    if (prey->isThere && prey->canBeHurt) {
      if (m_ignoring > 0 || (!Ignores(prey) && !isBehind))
        EnterFirst({CreatureMode::Sink}, context);
      else if (dares)
        Enter(CreatureMode::Approach, context);
    }
    return true;
  case CreatureMode::Sink:
    m_aim = prey->position;
    if (m_isOver)
      EnterFirst({CreatureMode::IdleSink}, context);
    return true;
  case CreatureMode::IdleSink:
    if (mustHide)
      EnterFirst({CreatureMode::Hide}, context);
    else if (!Sees(prey) || dares)
      EnterFirst({CreatureMode::Rise1}, context);
    return true;
  case CreatureMode::Hide:
    m_isHidden = m_isHidden || m_isOver;
    if (m_isHidden && distance > kReappearBeyond && (!Sees(prey) || dares))
      EnterFirst({CreatureMode::Rise2}, context);
    return true;
  case CreatureMode::Rise1:
    if (mustHide)
      EnterFirst({CreatureMode::Hide}, context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Idle}, context);
    return true;
  case CreatureMode::Rise2:
    if (m_isOver)
      EnterFirst({CreatureMode::IdleSink}, context);
    return true;
  case CreatureMode::Recover:
    if (m_isOver)
      EnterFirst({CreatureMode::Idle}, context);
    return true;
  case CreatureMode::TurnAway:
    if (m_isOver) {
      Calm(Draw(context.random, m_settings->ignore));
      EnterFirst({CreatureMode::Sink}, context);
    }
    return true;
  default: return false;
  }
}

bool Creature::IsOutside(const Vector& place, const CreatureSettings::Growing& range, bool checkPatrolHeight) const {
  if (m_homeRegion && !m_homeRegion(place))
    return true;
  if (checkPatrolHeight) {
    const float height = m_settings->patrolHeight.At(m_excitement);
    if (height > 0 && std::fabs(place[1] - m_home[1]) > height)
      return true;
  }
  const float most = range.At(m_excitement);
  if (most <= 0)
    return false;
  return (m_settings->flies ? Length(place - m_home) : FlatDistance(place, m_home)) > most;
}

// IgnoreThisTarget and IgnoresTargetOutsideLeashRange: it does not leave its home for him, except if he is close.
bool Creature::Ignores(const Prey* prey) const {
  if (!prey || !prey->isThere || !prey->isTarget || prey->isInWater != m_settings->swims || m_ignoring > 0)
    return true;
  if (!IsOutside(prey->position, m_settings->leash) || (m_settings->species == Species::TikTok && m_mode == CreatureMode::Attack))
    return false;
  const float near = FlatDistance(prey->position, position);
  if (near <= std::max(m_settings->attackDistance, 5.0f))
    return false;
  const float fromHome = FlatDistance(position, m_home), preyHome = FlatDistance(prey->position, m_home);
  return !(fromHome >= preyHome && near * near <= fromHome * fromHome * 0.5f);
}

// PickNewRetreatTarget: away from him, step by step
Vector Creature::PlaceToRetreat(const Prey& prey) const {
  const float step = m_retreatTargetDistance > 0 ? m_retreatTargetDistance : m_settings->retreatDistance > 0 ? m_settings->retreatDistance : 1.0f;
  Vector place = position + Direction(Flat(position - prey.position), {1, 0, 0}) * step;
  place[1] = m_home[1];
  return place;
}

void Creature::CommandTo(const Vector& point, Random& random, std::vector<Event>& events) {
  m_commanded = point;
  Context context{nullptr, nullptr, random, events};
  Enter(CreatureMode::Return, context);
}

// EnterEvadeMode: jumps away from Vexx
void Creature::EnterEvade(Context& context) {
  if (!context.prey)
    return;
  FollowPrey(*context.prey);
  Vector away = position - context.prey->position;
  away[1] *= 0.1f;
  velocity = velocity + Direction(away, Forward() * -1) * 2.0f;
}

// AdvanceEvadeMode: keeps distance between evadeDistance and 1.5 * evadeDistance
void Creature::AdvanceEvade(Context& context) {
  const Prey* const prey = context.prey;
  if (!prey || Ignores(prey))
    return EnterFirst({CreatureMode::Return}, context);
  const CreatureSettings& s = *m_settings;
  if (m_circlesShortly && m_modeTime >= s.circlesFor)
    return EnterFirst({CreatureMode::Approach, CreatureMode::Return}, context);
  if (m_isOver)
    return EnterFirst({CreatureMode::Attack, CreatureMode::Return}, context);
  if (!prey->canBeHurt && s.Can(CreatureMode::Taunt))
    return Enter(CreatureMode::Taunt, context);
  m_excitement = 1;
  const float near = s.evadeDistance > 0 ? s.evadeDistance : 3.0f, far = near * 1.5f;
  const float distance = Length(prey->position - position);
  if (distance < near) {
    const Vector away = Direction(position - prey->position, Forward() * -1);
    if (const float along = Dot(velocity, away); along < 1.0f)
      velocity = velocity + away * (1.0f - along);
    m_aim.reset();
  } else if (distance > far) {
    FollowPrey(*prey);
  }
}

// AdvanceRetreatMode and CheckRetreatTarget: turns back inside its home circle or region
void Creature::AdvanceRetreat(Context& context) {
  const Prey* const prey = context.prey;
  const float wanted = m_retreatTargetDistance > 0 ? m_retreatTargetDistance : m_settings->retreatDistance;
  if (m_isOver || !prey || (wanted > 0 && Length(prey->position - position) >= wanted))
    return EnterFirst({CreatureMode::Idle}, context);
  const bool outside = IsOutside(position, m_settings->patrol, true) || IsOutside(position, m_settings->leash);
  const bool badAim = !m_aim || FlatDistance(*m_aim, position) < 0.5f || IsOutside(*m_aim, m_settings->patrol, true);
  if (outside || badAim) {
    Vector goal = PlaceToRetreat(*prey);
    if (IsOutside(goal, m_settings->patrol, true) || IsOutside(goal, m_settings->leash))
      goal = m_home;
    m_aim = goal;
  }
}

// UpdateOutsideOfLeashBehavior, HandleEntryIntoWater, DoInfrequentUpdate, HandleEntryIntoRegion, and limited life time
void Creature::UpdateOutside(Context& context) {
  m_aliveTime += kStep;
  if (m_lifeTime > 0) {
    m_lifeTime -= kStep;
    if (m_lifeTime <= 0) {
      m_lifeTime = 0;
      m_isGone = true;
      context.events.push_back({Event::Kind::Gone});
      return;
    }
  }
  const bool isBoss = m_settings->species == Species::Sumo || IsLastYabu() || IsMummy() || IsYabu() || IsMonster();
  const bool inWater = context.world->FindWater(position) != nullptr;
  if (inWater && !m_wasInWater && !m_settings->flies && !isBoss) {
    context.events.push_back({Event::Kind::HitWater});
    if (m_aliveTime <= 0.2f) {
      m_isGone = true;
      context.events.push_back({Event::Kind::Gone});
      return;
    }
    if (m_mode == CreatureMode::StunnedFar || m_mode == CreatureMode::StunnedHigh) {
      health = 0;
      m_clipSpeed *= 0.3f;
    } else if (m_mode != CreatureMode::Die) {
      health = 0;
      Enter(CreatureMode::Die, context);
    }
  }
  m_wasInWater = inWater;
  constexpr float kDeepFall = 2.5f, kPatience = 20;
  const bool outside = IsOutside(position, {m_settings->leash.At(m_excitement) * 1.5f, 0});
  if (m_mode != CreatureMode::Die && outside && !Sees(context.prey) && !isBoss && !m_settings->noLostDespawn && !m_commanded)
    m_lost += kStep;
  else
    m_lost = 0;
  if (m_lost > kPatience && m_mode != CreatureMode::Die && !isBoss) {
    m_lost = 0;
    health = 0;
    context.events.push_back({Event::Kind::Lost});
    Enter(CreatureMode::Die, context);
  }
  if (!m_settings->noFallDeath && m_fallTime > kDeepFall && m_mode != CreatureMode::Die && !isBoss) {
    health = 0;
    Enter(CreatureMode::Die, context);
  }
}

// EnterModeAfterCollisionWithPlayer: out of its attack it goes on with EnterTauntOrNextBestMode, which without a taunt is
// EnterApproachOrNextBestMode, and that leads to the attack when he is in reach. So these do not rest and walk away:
bool Creature::GoesOnAfterTouch(Context& context) {
  switch (m_settings->species) {
  case Species::GooBeast: // it comes again
    if (!IsInReach(context, 1))
      EnterFirst({CreatureMode::Approach}, context);
    return true;
  case Species::BlastBug: // the same, and it has no time in which it ignores him
    if (m_mode != CreatureMode::Approach)
      EnterFirst({CreatureMode::Approach}, context);
    return true;
  case Species::Puggle: // it has neither taunt nor approach. Out of its run, the attack ends with him in hit stun: 2 s of rest
    if (m_mode == CreatureMode::Charge) { // (CCreature::EnterAttackOrNextBestMode). In its attack it simply stays.
      Calm(2);
      Enter(CreatureMode::Idle, context);
    }
    return true;
  default: return false;
  }
}

} // namespace vexxed
