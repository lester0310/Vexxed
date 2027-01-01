// The monster that Yabu becomes: his second form, with a medallion at its back.
//
// It walks to Vexx and around him, stabs, slaps, leaps and spits fire. After a slap that has missed, its head is in reach: a blow there stuns it.
// Then its medallion can be hit, so that it falls on its back, and there the ground blast hurts it. The rules follow CMonsterYabu
// in Yabu.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr std::size_t kHead = 0, kMedallion = 1; // CreatureSettings::parts
constexpr float kNear = 12, kTooNear = 5, kLeastSlap = 2.5f, kMostSlap = 6, kStab = 10, kLeastFire = 12;
constexpr float kRight = 90 * kRadians;

// By the health that is left, from 1 to 5: it becomes faster
struct Wave {
  float animation, turning, stunned, onBack;
  CreatureSettings::Seconds stab, fire; // seconds between them
};
constexpr std::array<Wave, 5> kWaves = {{
  {2.25f, 220, 1.5f, 0.75f, {2, 2}, {4, 6}},
  {2, 200, 1.75f, 1, {3, 2}, {7, 6}},
  {1.5f, 180, 2.25f, 1.5f, {4, 4}, {9, 6}},
  {1.25f, 160, 2.5f, 1.75f, {5, 4}, {13, 6}},
  {1, 140, 4, 6, {8, 4}, {13, 10}},
}};
constexpr CreatureSettings::Seconds kApproachFor = {5, 4}, kSlapEvery = {5, 10};

const Wave& WaveOf(float health) { return kWaves[static_cast<std::size_t>(std::clamp(static_cast<int>(health), 1, 5) - 1)]; }

} // namespace

void Creature::RestMonster(Random& random) {
  const Wave& wave = WaveOf(health);
  m_beast.stabIn = Draw(random, wave.stab);
  m_beast.fireIn = Draw(random, wave.fire);
}

// How fast it turns, in degrees a second
float Creature::MonsterTurn() const { return WaveOf(health).turning * m_beast.turnFactor; }

void Creature::EnterMonster(CreatureMode before, Context& context) {
  Beast& beast = m_beast;
  const Vector* const prey = context.prey ? &context.prey->position : nullptr;
  beast.previous = before;
  switch (before) { // what it does when it leaves a mode
  case CreatureMode::Arise:
    RestMonster(context.random);
    beast.approachesFor = Draw(context.random, kApproachFor);
    beast.slapIn = Draw(context.random, kSlapEvery);
    break;
  case CreatureMode::AttackStab: beast.stabIn = Draw(context.random, WaveOf(health).stab); break;
  case CreatureMode::AttackSlap: beast.slapIn = Draw(context.random, kSlapEvery); break;
  case CreatureMode::FireBreathe: beast.fireIn = Draw(context.random, WaveOf(health).fire); break;
  case CreatureMode::AttackLand: beast.onlyFire = health < 2; break;
  case CreatureMode::JumpTurn:
    beast.isCharging = false;
    beast.turnFactor = 1;
    break;
  case CreatureMode::Recover: beast.wasHit = false; break;
  default: break;
  }

  m_aim.reset();
  switch (m_mode) {
  case CreatureMode::Approach:
  case CreatureMode::Inhale:
  case CreatureMode::AttackLand:
    if (prey)
      m_aim = *prey;
    break;
  case CreatureMode::Flank:
    if (beast.flanksFor < 0) { // EnterFlankMode: after a slap or a stab it goes on with the walk that it had begun
      beast.flanksFor = 0;
      beast.side = Happens(context.random, 0.5f) ? 1.0f : -1.0f;
    }
    break;
  case CreatureMode::SlapMiss: m_clipSpeed = WaveOf(health).animation; break;
  case CreatureMode::AttackJump:
    beast.fallsIn = -1;
    RestMonster(context.random);
    beast.slapIn = Draw(context.random, kSlapEvery);
    break;
  case CreatureMode::JumpTurn: { // over Vexx, or across the citadel, or it only turns
    if (prey)
      m_aim = *prey;
    if (beast.isCharging) {
      m_clipSpeed = 1.25f;
      beast.turnFactor = 6;
      break;
    }
    constexpr float kFar = 17.5f, kFlight = 0.75f, kAside = 22.5f * kRadians, kInside = 2.5f;
    beast.quickTurns = 0;
    beast.turnFactor = beast.leapsOver ? 4.0f : 2.0f;
    Vector way = beast.leap;
    if (!beast.leapsOver) {
      const Vector middle = Direction(Flat(m_ring.middle - position), Forward());
      const float angle = std::atan2(middle[0], middle[2]) + Draw(context.random, -kAside, kAside);
      way = Vector{std::sin(angle), 0, std::cos(angle)} * kFar;
    }
    if (m_ring.radius > 0) // it must land in the citadel
      if (const Vector end = Flat(position + way - m_ring.middle); Length(end) > m_ring.radius - kInside)
        way = Flat(m_ring.middle + Direction(end, {1, 0, 0}) * (m_ring.radius - kInside) - position);
    velocity = way * (1 / kFlight) + Vector{0, kGravity * m_settings->gravity * kFlight / 2, 0};
    onGround = false;
    break;
  }
  default: break;
  }
}

bool Creature::SlapsPrey(float widest, Context& context) {
  const float distance = FlatDistance(context.prey->position, position);
  if (std::fabs(AngleTo(context.prey->position)) >= widest || distance < kLeastSlap || distance > kMostSlap)
    return false;
  Enter(CreatureMode::AttackSlap, context);
  return true;
}

bool Creature::StabsPrey(Context& context) {
  if (std::fabs(AngleTo(context.prey->position)) >= 60 * kRadians || FlatDistance(context.prey->position, position) >= kStab)
    return false;
  Enter(CreatureMode::AttackStab, context);
  return true;
}

// AttemptAttack: true if it does something else now
bool Creature::AttacksAsMonster(Context& context) {
  Beast& beast = m_beast;
  const Prey& prey = *context.prey;
  if (!prey.canBeHurt)
    return false;
  const float distance = FlatDistance(prey.position, position);
  if (beast.fireIn <= 0 || prey.isHanging) { // IsPlayerInLedgeGrabMode: at a ledge he cannot get away from the fire
    if (health < 3 && (health < 2 || Happens(context.random, 0.5f)))
      beast.repeats = 4;
    if (distance >= kLeastFire)
      return Enter(CreatureMode::Inhale, context), true;
    beast.firesNext = true; // too near: it leaps away first
    beast.onlyFire = false;
    return Enter(CreatureMode::JumpTurn, context), true;
  }
  if (!beast.onlyFire && beast.slapIn <= 0 && SlapsPrey(22.5f * kRadians, context))
    return true;
  if (!beast.onlyFire && beast.stabIn <= 0 && StabsPrey(context))
    return true;
  if (m_mode == CreatureMode::Flank)
    return false;
  if (distance * distance < kLeastSlap * kLeastSlap + 1)
    return Enter(CreatureMode::Flank, context), true;
  constexpr float kLeaps = 7, kRuns = 2, kBeyond = 11, kChance = 0.2f;
  if (distance < kLeaps && Length(beast.preyRuns) > kRuns && std::fabs(AngleTo(prey.position)) < kRight / 2 && Happens(context.random, kChance)) {
    const Vector way = Direction(Flat(prey.position - position), Forward()) * kBeyond;
    if (FlatDistance(prey.position + way, m_ring.middle) < m_ring.radius) {
      beast.leap = way;
      beast.leapsOver = true;
      return Enter(CreatureMode::JumpTurn, context), true;
    }
  }
  return false;
}

// DetectPlayerAttack, AdvanceApproachMode and AdvanceFlankMode
void Creature::HuntAsMonster(Context& context) {
  Beast& beast = m_beast;
  const Prey& prey = *context.prey;
  const float distance = FlatDistance(prey.position, position), angle = std::fabs(AngleTo(prey.position));
  if (distance <= kMostSlap && angle > kRight) { // he is behind it
    if (beast.quickTurns <= 0 && beast.previous != CreatureMode::SlapMiss && Happens(context.random, 0.6f)) {
      beast.isCharging = true;
      ++beast.quickTurns;
    }
    return Enter(CreatureMode::JumpTurn, context);
  }
  m_aim = prey.position;
  if (m_mode == CreatureMode::Approach) {
    constexpr float kFeels = 7;
    if ((prey.attackKind == AttackKind::Uppercut || prey.attackKind == AttackKind::Kick) && distance <= kFeels && angle < 80 * kRadians)
      return Enter(CreatureMode::Flank, context);
    if (beast.approachesFor > 0 && distance >= kTooNear)
      AttacksAsMonster(context);
    else if (distance < kNear && angle < 80 * kRadians)
      Enter(CreatureMode::Flank, context);
    return;
  }
  // It walks around him.
  constexpr float kFlanksFor = 2.5f, kSpeed = 3.5f, kAhead = 3.5f;
  if ((beast.flanksFor += kStep) > kFlanksFor) {
    beast.flanksFor = -1;
    beast.approachesFor = Draw(context.random, kApproachFor);
    return Enter(CreatureMode::Approach, context);
  }
  const Vector out = Direction(Flat(position - prey.position), Forward() * -1);
  const float nearer = std::clamp(m_settings->flankDistance - distance, -1.0f, 1.0f);
  const Vector way = Direction(Vector{out[2], 0, -out[0]} * beast.side + out * nearer, out);
  if (m_ring.radius > 0 && FlatDistance(position + way * kAhead, m_ring.middle) > m_ring.radius && Dot(way, position - m_ring.middle) > 0) {
    beast.flanksFor = -1;
    return Enter(CreatureMode::JumpTurn, context);
  }
  if (!AttacksAsMonster(context))
    m_carried = m_carried + way * (kSpeed * kStep);
}

void Creature::HearMonster(std::string_view message) {
  if (message == "LaunchFireball")
    m_beast.mustSpit = true;
  else if (message.starts_with(kModeMessage))
    if (const CreatureMode mode = FindCreatureMode(message.substr(kModeMessage.size())); mode == CreatureMode::Arise && m_mode == CreatureMode::Idle)
      m_beast.mustArise = true;
}

bool Creature::AdvanceMonster(Context& context) {
  Beast& beast = m_beast;
  const Prey* const prey = context.prey;
  if (std::exchange(beast.mustArise, false))
    return Enter(CreatureMode::Arise, context), true;
  if (!prey || m_mode == CreatureMode::Idle)
    return true;
  if (m_mode == CreatureMode::Die)
    return false;
  beast.preyRuns = Flat(prey->position - std::exchange(beast.preyBefore, prey->position)) * (1 / kStep);
  const bool walks = m_mode == CreatureMode::Approach || m_mode == CreatureMode::Flank;
  const bool isHelpless = m_mode == CreatureMode::OnBack || m_mode == CreatureMode::Stunned || m_mode == CreatureMode::HitReaction;
  if (!prey->isThere && m_mode != CreatureMode::Taunt && !isHelpless && (walks || m_clipEnded))
    return Enter(CreatureMode::Taunt, context), true;
  if (m_mode != CreatureMode::Arise && m_mode != CreatureMode::AttackJump && m_mode != CreatureMode::AttackLand)
    for (float* const left : {&beast.approachesFor, &beast.stabIn, &beast.slapIn, &beast.fireIn})
      *left -= kStep;
  if (walks)
    return HuntAsMonster(context), true;

  switch (m_mode) {
  case CreatureMode::Arise:
  case CreatureMode::AttackStab:
  case CreatureMode::SlapHit:
    if (m_clipEnded)
      Enter(CreatureMode::Approach, context);
    break;
  case CreatureMode::Taunt:
    if (m_clipEnded)
      Enter(CreatureMode::Idle, context);
    break;
  case CreatureMode::AttackSlap:
    if (m_clipEnded)
      Enter(prey->canBeHurt ? CreatureMode::SlapMiss : CreatureMode::SlapHit, context);
    break;
  case CreatureMode::SlapMiss: // now its head is in reach
    if (Length(prey->position - position) < kTooNear && std::fabs(AngleTo(prey->position)) > 60 * kRadians)
      Enter(CreatureMode::JumpTurn, context);
    else if (m_clipEnded)
      Enter(CreatureMode::Approach, context);
    break;
  case CreatureMode::HitInFace:
    if (m_clipEnded)
      Enter(CreatureMode::Stunned, context);
    break;
  case CreatureMode::Stunned:
    if (m_modeTime > WaveOf(health).stunned) {
      beast.firesNext = true;
      Enter(CreatureMode::JumpTurn, context);
    }
    break;
  case CreatureMode::HitInAss:
    if (m_clipEnded)
      Enter(CreatureMode::OnBack, context);
    break;
  case CreatureMode::OnBack:
    if (m_modeTime > WaveOf(health).onBack)
      Enter(CreatureMode::Recover, context);
    break;
  case CreatureMode::HitReaction:
    if (m_clipEnded)
      Enter(health < 1 ? CreatureMode::Die : CreatureMode::Recover, context);
    break;
  case CreatureMode::Recover:
    if (m_clipEnded)
      Enter(CreatureMode::AttackJump, context);
    break;
  case CreatureMode::AttackJump: { // out of sight, and down on him
    constexpr float kStaysAbove = 0.55f, kInside = 2.5f;
    if (!m_clipEnded)
      break;
    if (beast.fallsIn >= 0) {
      if ((beast.fallsIn -= kStep) < 0)
        Enter(CreatureMode::AttackLand, context);
      break;
    }
    beast.fallsIn = kStaysAbove;
    Vector place = prey->position;
    if (const Vector out = Flat(place - m_ring.middle); m_ring.radius > 0 && Length(out) > m_ring.radius - kInside)
      place = m_ring.middle + Direction(out, {1, 0, 0}) * (m_ring.radius - kInside);
    position = {place[0], position[1], place[2]};
    break;
  }
  case CreatureMode::AttackLand:
    if (m_modeTime > 0.2f)
      m_aim.reset();
    if (m_clipEnded)
      Enter(CreatureMode::Approach, context);
    break;
  case CreatureMode::Inhale:
    m_aim = prey->position;
    if (m_clipEnded)
      Enter(CreatureMode::FireBreathe, context);
    break;
  case CreatureMode::FireBreathe:
    if (std::exchange(beast.mustSpit, false)) {
      Event event{Event::Kind::Spits};
      event.push = prey->position + beast.preyRuns * Draw(context.random, 0.025f, 0.075f); // where he will be
      context.events.push_back(event);
    }
    if (!m_clipEnded)
      break;
    Enter(--beast.repeats >= 0 ? CreatureMode::Inhale : CreatureMode::Approach, context);
    beast.repeats = std::max(beast.repeats, 0);
    break;
  case CreatureMode::JumpTurn:
    if (m_modeTime > 0.5f && onGround)
      velocity = {};
    if (!m_clipEnded)
      break;
    if (std::exchange(beast.firesNext, false))
      Enter(CreatureMode::Inhale, context);
    else if (const bool leaped = std::exchange(beast.leapsOver, false); leaped || beast.isCharging) {
      const bool slaps = Happens(context.random, 0.5f);
      if (!(slaps ? SlapsPrey((leaped ? 22.5f : 45) * kRadians, context) : StabsPrey(context)))
        Enter(CreatureMode::Approach, context);
    } else {
      Enter(CreatureMode::Approach, context);
    }
    break;
  default: break;
  }
  return true;
}

// It is solid, except where he must come near.
void Creature::TouchMonster(Context& context) {
  const bool isAway = m_mode == CreatureMode::OnBack || m_mode == CreatureMode::HitReaction || m_mode == CreatureMode::HitInAss || m_mode == CreatureMode::AttackJump ||
                      m_mode == CreatureMode::AttackLand || (m_mode == CreatureMode::JumpTurn && m_modeTime < 0.5f);
  if (isAway)
    return;
  constexpr float kPush = 6;
  Event push{Event::Kind::Pushed};
  push.push = Direction(Flat(context.prey->position - Middle()), Forward()) * kPush;
  context.events.push_back(push);
}

// HandleDamage, and the links of its medallion. Nothing else hurts it.
void Creature::TakeAsMonster(const Blow& blow, Context& context) {
  constexpr float kStillOnBack = 2.3f; // of Recover
  const auto hits = [&](std::size_t part) {
    if (part >= std::min(m_parts.size(), m_settings->parts.size()))
      return false;
    const Vector place = position + Turned(m_parts[part]), way = blow.to - blow.from;
    const float along = Dot(way, way), at = along > 0 ? std::clamp(Dot(place - blow.from, way) / along, 0.0f, 1.0f) : 0;
    return Length(place - (blow.from + way * at)) <= blow.radius + m_settings->parts[part].radius;
  };
  float damage = 0;
  CreatureMode next = CreatureMode::None;
  if (m_mode == CreatureMode::SlapMiss && hits(kHead))
    next = CreatureMode::HitInFace;
  else if (m_mode == CreatureMode::Stunned && (blow.kind == AttackKind::Uppercut || blow.kind == AttackKind::Kick) && hits(kMedallion))
    next = CreatureMode::HitInAss;
  else if (blow.kind == AttackKind::Pound && hits(kMedallion) &&
           (m_mode == CreatureMode::OnBack || (m_mode == CreatureMode::Recover && !m_beast.wasHit && m_modeTime < kStillOnBack))) {
    next = CreatureMode::HitReaction;
    damage = 1;
  }
  if (next == CreatureMode::None)
    return;
  m_lastBlow = blow.number;
  health -= damage;
  context.events.push_back({Event::Kind::Hit, CreatureMode::None, CreatureMode::None, blow.kind, damage});
  Enter(next, context);
  m_beast.wasHit = m_beast.wasHit || damage > 0;
}

} // namespace vexxed
