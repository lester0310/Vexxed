// The Sumo, the boss in the ring of water: nothing hurts him, so Vexx must push him out of the ring from behind, or let him run out of
// it, and hit him from behind once more while he fights for his balance. After three rounds the ring is only a small stone, and the
// fourth one ends the fight.
//
// The level tells him when a round begins, and where the ring is; its links let the ring fall apart and bring both back into the middle.
// The rules follow CSumo and CSumo2 in Sumo.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr float kFar = 1000, kPreyRadius = 0.3f;
constexpr float kFast = 5; // times his usual speed, while he gets ready for something

} // namespace

// HandleHey. The next step does it, because only that knows everything.
void Creature::HearRound(std::string_view message) {
  if (message == "RoundStarted")
    m_sumo.mustBegin = true;
  else if (message == kResetMessage)
    m_sumo.mustReset = true;
  else if (message == "PunchedPlayer") // these two come from the animations of the first Sumo
    m_sumo.mustPunch = true;
  else if (message == "ReleasePlayer")
    m_sumo.mustToss = true;
  else if (message == "SumoScore")
    m_sumo.hasScored = true;
}

// InitializeData: how often he has lost stays
void Creature::BeginRound(Random& random) {
  const CreatureSettings& s = *m_settings;
  const int lost = m_sumo.lost, won = m_sumo.won;
  m_sumo = {};
  m_sumo.mustReset = false;
  m_sumo.lost = lost;
  m_sumo.won = won;
  m_sumo.dashIn = s.dashEvery + Draw(random, -s.dashVaries, s.dashVaries);
  m_sumo.summonIn = s.summonEvery + Draw(random, -s.summonVaries, s.summonVaries);
  RestCall(random);
}

// Until he waves at Vexx to come
void Creature::RestCall(Random& random) {
  constexpr float kEvery = 7, kVaries = 2;
  m_sumo.callIn = kEvery + Draw(random, -kVaries, kVaries);
  m_sumo.waited = 0;
}

float Creature::EdgeDistance(const Vector& place) const { return FlatDistance(place, m_ring.middle) - m_ring.radius; }

// IsCloseToEdgeAndFacingAwayFromCenter
bool Creature::LooksOverEdge(float margin) const {
  constexpr float kAside = 85 * kRadians;
  return EdgeDistance(position) >= margin && Dot(Direction(Flat(m_ring.middle - position), Forward()), Forward()) <= std::cos(kAside);
}

float Creature::SumoSpeed() const {
  const auto round = static_cast<std::size_t>(std::clamp(m_sumo.lost, 0, 3));
  return m_mode == CreatureMode::Attack ? m_settings->roundDashes[round] : m_settings->roundMoves[round];
}

// Out there, only his fight for balance keeps him up.
bool Creature::IsSumoFloating() const {
  return m_settings->species == Species::Sumo && (m_mode == CreatureMode::Stunned || IsKnockedOut());
}

bool Creature::IsKnockedOut() const {
  return m_mode == CreatureMode::EdgeGrab || m_mode == CreatureMode::Knockout || m_mode == CreatureMode::FirstKnockout || m_mode == CreatureMode::SecondKnockout;
}

void Creature::EnterSumo(Context& context) {
  Wrestler& sumo = m_sumo;
  sumo.looksAt.reset();
  sumo.turnFactor = 1;
  if (m_settings->grabs)
    EnterFirstSumo(context);
  switch (m_mode) {
  case CreatureMode::Return: m_aim = m_ring.middle; break;
  case CreatureMode::Attack:
    sumo.canFallOut = true;
    sumo.dashIn = m_settings->dashEvery + Draw(context.random, -m_settings->dashVaries, m_settings->dashVaries);
    sumo.dash = Direction(Flat(context.prey ? context.prey->position - position : Forward()), Forward());
    break;
  case CreatureMode::Stunned:
    sumo.looksAt = position + Direction(Flat(position - m_ring.middle), Forward()) * kFar;
    sumo.turnFactor = 10;
    velocity = {};
    break;
  case CreatureMode::Taunt:
  case CreatureMode::PreAttack:
  case CreatureMode::SummonRock: sumo.turnFactor = kFast; break;
  case CreatureMode::Presummon: velocity = {}; break;
  case CreatureMode::EdgeGrab:
  case CreatureMode::FirstKnockout:
  case CreatureMode::SecondKnockout:
  case CreatureMode::Knockout: ++sumo.lost; break;
  default: break;
  }
}

// DoBellyBounce
bool Creature::BounceWithBelly(Context& context) {
  constexpr float kNear = 4;
  const bool isBusy = m_mode == CreatureMode::BellyBounce || m_mode == CreatureMode::Presummon || m_mode == CreatureMode::SummonRock || m_mode == CreatureMode::ThrowRock || IsGrabbing() || !m_sumo.mayBounce;
  if (isBusy || std::fabs(AngleTo(context.prey->position)) >= 60 * kRadians || FlatDistance(position, context.prey->position) >= kNear || LooksOverEdge(-2))
    return false;
  Enter(CreatureMode::BellyBounce, context);
  return true;
}

// SetMode(22): not too near to the edge
void Creature::SummonRocks(Context& context) { Enter(EdgeDistance(position) > -1.2f ? CreatureMode::Return : CreatureMode::Presummon, context); }

void Creature::AdvanceSumoApproach(Context& context) {
  // By the rounds that he has lost: he notices that somebody is behind him while he is near the edge.
  constexpr float kNotices[] = {0.5f, 1, 1, 1}, kFirstNotices[] = {0, 0.05f, 1, 1};
  constexpr float kPatience = 3;
  const float angle = std::fabs(AngleTo(context.prey->position));
  m_aim = m_sumo.looksAt = context.prey->position;
  const bool notices = m_sumo.waited > kPatience || Happens(context.random, (m_settings->grabs ? kFirstNotices : kNotices)[std::clamp(m_sumo.lost, 0, 3)]);
  if (notices && EdgeDistance(position) > -3.5f && angle > 90 * kRadians) {
    m_sumo.approachesNext = true;
    return Enter(CreatureMode::Taunt, context); // he turns around quickly
  }
  if (BounceWithBelly(context))
    return;
  if (m_sumo.summonIn < 0)
    SummonRocks(context);
  else if (m_sumo.dashIn < 0)
    Enter(CreatureMode::Taunt, context);
  else if (m_sumo.callIn < 0 && angle < 30 * kRadians)
    Enter(CreatureMode::ComeOn, context);
}

bool Creature::AdvanceSumo(Context& context) {
  Wrestler& sumo = m_sumo;
  sumo.stopsFor = std::max(sumo.stopsFor - kStep, 0.0f);
  if (!context.prey)
    return true;
  const Prey& prey = *context.prey;
  if (sumo.mustReset) {
    const bool begins = sumo.mustBegin;
    BeginRound(context.random);
    sumo.mustBegin = begins;
    velocity = {};
    if (m_mode != CreatureMode::Idle)
      Enter(CreatureMode::Idle, context);
  }
  if (std::exchange(sumo.mustBegin, false)) {
    if (m_settings->grabs) { // CSumo1::HandleHey: with every "RoundStarted", whether he fights already or not
      Event restores{Event::Kind::Says};
      restores.name = "RestoreUserControl";
      context.events.push_back(restores);
    }
    if (!sumo.isFighting && prey.isThere) {
      sumo.isFighting = sumo.approachesNext = true;
      Enter(CreatureMode::Taunt, context);
    }
  }
  if (m_settings->grabs && AdvanceFirstSumo(context))
    return true;
  if (!m_settings->grabs && !prey.isThere && m_mode != CreatureMode::Idle && m_mode != CreatureMode::Laugh)
    Enter(CreatureMode::Laugh, context);

  const bool canFight = !prey.isHanging && EdgeDistance(prey.position) <= 1;
  if (sumo.isFighting) {
    if ((m_mode == CreatureMode::Approach || m_mode == CreatureMode::PreAttack) && !canFight)
      Enter(CreatureMode::Patrol, context);
    sumo.dashIn -= kStep;
    sumo.summonIn -= kStep;
    sumo.callIn -= kStep;
    sumo.waited += kStep;
  }

  switch (m_mode) {
  case CreatureMode::Patrol:
    // The ring is smaller each time, but the places come from the first one: beyond the edge he would wait for ever.
    if (constexpr float kInside = -1; m_aim && EdgeDistance(*m_aim) > kInside)
      m_aim = m_ring.middle + Direction(Flat(*m_aim - m_ring.middle), {}) * std::max(m_ring.radius + kInside, 0.0f);
    sumo.looksAt = m_aim;
    if (canFight && !LooksOverEdge(-2))
      Enter(CreatureMode::Approach, context);
    else if (!m_aim || FlatDistance(*m_aim, position) < 0.5f)
      m_aim = PlaceToPatrol(context.random);
    else if (sumo.summonIn < 0 && prey.isHanging)
      SummonRocks(context);
    break;
  case CreatureMode::Approach: AdvanceSumoApproach(context); break;
  case CreatureMode::Return:
    sumo.looksAt = m_aim;
    if (m_modeTime > 0.75f)
      Enter(CreatureMode::Presummon, context);
    break;
  case CreatureMode::Taunt:
    if (!sumo.hasHit || sumo.approachesNext) // else he enjoys it
      sumo.looksAt = prey.position;
    if (!m_clipEnded)
      break;
    if (std::exchange(sumo.approachesNext, false) || std::exchange(sumo.hasHit, false))
      Enter(CreatureMode::Approach, context);
    else
      Enter(LooksOverEdge(-3) ? CreatureMode::Patrol : CreatureMode::PreAttack, context);
    break;
  case CreatureMode::PreAttack:
    sumo.looksAt = prey.position;
    if (m_clipEnded)
      Enter(CreatureMode::Attack, context);
    break;
  case CreatureMode::Attack: m_aim = sumo.looksAt = position + sumo.dash * kFar; break;
  case CreatureMode::Stunned: // he has found his balance again
    if (m_isOver) {
      sumo.approachesNext = true;
      sumo.canFallOut = false;
      Enter(CreatureMode::Taunt, context);
    }
    break;
  case CreatureMode::BellyBounce:
    if (m_clipEnded)
      Enter(sumo.hasHit ? CreatureMode::Taunt : CreatureMode::Approach, context);
    break;
  case CreatureMode::ComeOn:
    if (m_clipEnded) {
      RestCall(context.random);
      Enter(CreatureMode::Approach, context);
    }
    break;
  case CreatureMode::Flinch:
    if (m_clipEnded)
      Enter(CreatureMode::Approach, context);
    break;
  case CreatureMode::Laugh:
    if (m_clipEnded)
      Enter(CreatureMode::Idle, context);
    break;
  case CreatureMode::Presummon:
    if (m_clipEnded && m_settings->grabs) {
      Enter(CreatureMode::SummonPrey, context);
    } else if (m_clipEnded) {
      sumo.thrown = 0;
      sumo.rocks = 2 + std::min(static_cast<int>(Draw(context.random, 0, 3)), 2);
      Enter(CreatureMode::SummonRock, context);
    }
    break;
  case CreatureMode::SummonRock:
    sumo.looksAt = prey.position;
    if (m_clipEnded)
      Enter(CreatureMode::ThrowRock, context);
    break;
  case CreatureMode::ThrowRock:
    sumo.looksAt = prey.position;
    if (!m_clipEnded)
      break;
    if (sumo.thrown++ < sumo.rocks) { // so one more than that
      Enter(CreatureMode::SummonRock, context);
    } else {
      sumo.summonIn = m_settings->summonEvery + Draw(context.random, -m_settings->summonVaries, m_settings->summonVaries);
      Enter(CreatureMode::Approach, context);
    }
    break;
  case CreatureMode::EdgeGrab:
  case CreatureMode::Knockout:
    if (m_clipEnded && m_clipSpeed > 0) { // he stays like that until the level does something
      m_clipSpeed = 0;
      context.events.push_back({m_mode == CreatureMode::EdgeGrab ? Event::Kind::LostRound : Event::Kind::Ended});
    }
    break;
  default: break;
  }

  if (const bool wasInRing = std::exchange(sumo.isInRing, EdgeDistance(position) < 0);
      wasInRing && !sumo.isInRing && sumo.canFallOut && !IsSumoFloating() && sumo.isFighting)
    Enter(CreatureMode::Stunned, context);
  TurnSumo();
  return true;
}

void Creature::TurnSumo() {
  if (m_sumo.looksAt) {
    const float most = m_settings->roundTurns[static_cast<std::size_t>(std::clamp(m_sumo.lost, 0, 3))] * m_sumo.turnFactor * kRadians * kStep;
    yaw = std::remainder(yaw + std::clamp(AngleTo(*m_sumo.looksAt), -most, most), 2 * kPi);
  }
}

// HandleCollisionWithPlayer: in a dash and with his belly he throws Vexx back.
void Creature::TouchSumo(Context& context) {
  const Prey& prey = *context.prey;
  if (IsKnockedOut() || m_sumo.hasPrey || m_mode == CreatureMode::Toss)
    return;
  const Vector away = Direction(Flat(prey.position - position), Forward());
  const bool isInFront = std::fabs(AngleTo(prey.position)) < 60 * kRadians;
  const bool isDashing = m_mode == CreatureMode::Attack, bounces = m_mode == CreatureMode::BellyBounce;
  // A tackle can overlap Vexx for several frames. Let the current knockback finish before another hit.
  if (m_sumo.isFighting && isInFront && (isDashing || bounces) && prey.canBeHurt && !StopsButtons()) {
    Event hurt{Event::Kind::Hurt};
    hurt.amount = m_settings->touchDamage;
    hurt.isThrown = true;
    m_sumo.stopsFor = 0.5f;
    hurt.push = away * (m_settings->throwsBack * (isDashing ? m_settings->dashThrows : 1)) + Vector{0, m_settings->throwsUp, 0};
    context.events.push_back(hurt);
  }
  const float reach = m_settings->radius + kPreyRadius, height = prey.position[1] - Middle()[1];
  const float inside = std::sqrt(std::max(reach * reach - height * height, 0.0f)) - FlatDistance(prey.position, Middle());
  if (inside > 0) {
    Event shove{Event::Kind::Shoved};
    shove.push = Direction(Flat(prey.position - Middle()), away) * inside;
    context.events.push_back(shove);
  }
  if (!m_sumo.isFighting)
    return;
  if (bounces)
    m_sumo.hasHit = m_sumo.hasHit || isInFront;
  else
    BounceWithBelly(context);
}

// HandleAttackFromPlayer: from behind a blow pushes him, or ends the round when he is out of the ring. From the front he answers it.
void Creature::TakeAsSumo(const Blow& blow, const Prey& prey, Context& context) {
  context.events.push_back({Event::Kind::Hit, CreatureMode::None, CreatureMode::None, blow.kind, 0});
  if (!m_sumo.isFighting || IsKnockedOut())
    return;
  RestCall(context.random);
  const int rounds = m_settings->grabs ? 2 : 3;
  const CreatureMode next = !m_settings->grabs ? CreatureMode::EdgeGrab : m_sumo.lost == 0 ? CreatureMode::FirstKnockout : CreatureMode::SecondKnockout;
  const bool isBehind = std::fabs(AngleTo(prey.position)) > 120 * kRadians;
  if (m_mode == CreatureMode::Stunned) {
    if (isBehind)
      Enter(m_sumo.lost < rounds ? next : CreatureMode::Knockout, context);
  } else if (blow.kind == AttackKind::Pound) { // the ground shakes, but not he
  } else if (!isBehind) {
    BounceWithBelly(context);
  } else if (!m_sumo.isInRing) {
    Enter(CreatureMode::Stunned, context);
  } else if (m_mode != CreatureMode::SummonRock && m_mode != CreatureMode::ThrowRock && !IsGrabbing()) {
    if (m_mode == CreatureMode::Presummon)
      m_sumo.summonIn = m_settings->summonEvery + Draw(context.random, -m_settings->summonVaries, m_settings->summonVaries);
    m_sumo.canFallOut = true;
    const auto kind = static_cast<std::size_t>(blow.kind);
    velocity = PushWay(blow, prey) * (blow.back * m_settings->back[kind] * m_settings->flinches);
    Enter(CreatureMode::Flinch, context);
  }
}

} // namespace vexxed
