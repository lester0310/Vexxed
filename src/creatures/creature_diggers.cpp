// Flopper: it follows Vexx below the ground, and only a small hill is seen of it. Then it dives at him out of the ground, or
// comes up right under him. Sliph: a worm in a hole that seizes him and throws him away.
//
// The rules follow Flopper.cpp and Sliph.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"
#include "flying_things.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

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

// ----- Sliph: it lives in a hole, and has seven attacks, one for each distance -----

namespace {

constexpr float kThrowsAfter = 0.6f; // its links say "ThrowPlayer" at this moment of the animation

bool IsBite(CreatureMode mode) { return mode >= CreatureMode::Attack1 && mode <= CreatureMode::Attack7; }

} // namespace

bool Creature::IsSeizing() const { return m_mode == CreatureMode::Seize && m_modeTime < kThrowsAfter; }

Vector Creature::Head() const { return m_parts.empty() ? Middle() : position + Turned(m_parts.back()); }

// HeadTrackCallBack
std::optional<Creature::NeckBend> Creature::Neck() const {
  constexpr float kMore[] = {-60, -75, -60, 60, 90, 180, 135}; // degrees
  if (m_settings->species != Species::Sliph || !m_aim || (m_mode != CreatureMode::Attack && !IsBite(m_mode)))
    return std::nullopt;
  const auto bite = static_cast<int>(m_mode) - static_cast<int>(CreatureMode::Attack1);
  return NeckBend{*m_aim, m_mode == CreatureMode::Attack ? 0 : kMore[bite] * kRadians};
}

// HeadTrackCallBack of CBaseGooBeast, CShark and CRex
std::optional<Creature::HeadTurn> Creature::HeadAim(const Vector& prey) const {
  if (m_settings->species == Species::GooBeast || m_settings->species == Species::MiniGooBeast)
    return HeadTurn{9, prey, 50 * kRadians, 60 * kRadians, 0};
  if (m_settings->species == Species::Shark && m_aim)
    return HeadTurn{13, *m_aim, 10 * kRadians, 35 * kRadians, 2};
  if (IsMonster())
    return HeadTurn{6, prey, 20 * kRadians, 60 * kRadians, 2};
  // CRex::Update: only in the animations with the flag 8, and not when he runs right beside him
  const bool looks = m_mode == CreatureMode::Patrol || m_mode == CreatureMode::Growl || (m_mode == CreatureMode::Run && Length(Flat(prey - position)) >= std::sqrt(7.0f));
  if (m_settings->species == Species::Rex && looks)
    return HeadTurn{3, prey, 50 * kRadians, 60 * kRadians, 2, true};
  return std::nullopt;
}

bool Creature::AdvanceSliph(Context& context) {
  const Prey* const prey = context.prey;
  const auto canSeize = [&] { // its head has arrived at him
    constexpr float kReach = 2;
    return prey && prey->canBeHurt && prey->isThere && Length(Head() - prey->position) < kReach;
  };
  if (m_mode == CreatureMode::Attack || IsBite(m_mode)) {
    if (m_modeTime > 0.1f && canSeize()) {
      Event event{Event::Kind::Says};
      event.name = "AttachPlayer";
      context.events.push_back(event);
      Enter(CreatureMode::Seize, context);
      context.events.push_back({Event::Kind::Seizes});
      return true;
    }
  }
  switch (m_mode) {
  case CreatureMode::Hide:
    m_isHidden = true;
    if (prey && !Ignores(prey) && Sees(prey))
      Enter(CreatureMode::ComeOut, context);
    else if (m_modeTime >= m_left)
      Enter(CreatureMode::Peek, context);
    return true;
  case CreatureMode::Peek:
  case CreatureMode::ComeOut:
  case CreatureMode::GoIn:
    if (m_isOver)
      Enter(m_mode == CreatureMode::Peek ? CreatureMode::GoIn : m_mode == CreatureMode::GoIn ? CreatureMode::Hide : CreatureMode::Idle, context);
    return true;
  case CreatureMode::Idle: {
    constexpr float kReach = 7.25f, kAhead = 15 * kRadians;
    if (!prey || Ignores(prey)) {
      m_aim.reset();
      if (m_isOver)
        Enter(CreatureMode::GoIn, context);
      return true;
    }
    m_aim = prey->position;
    if (FlatDistance(prey->position, position) < kReach && std::fabs(AngleTo(prey->position)) < kAhead &&
        !context.world->FindHit(Head(), prey->position - Head(), 0)) {
      Enter(CreatureMode::Attack, context);
      m_aim = prey->position; // where he is now
    }
    return true;
  }
  case CreatureMode::Attack:
    if (m_modeTime > 0.2f) {
      constexpr float kFarthest[] = {1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6};
      const float distance = m_aim ? FlatDistance(*m_aim, position) : 0;
      const auto number = std::upper_bound(std::begin(kFarthest), std::end(kFarthest), distance) - std::begin(kFarthest);
      Enter(static_cast<CreatureMode>(static_cast<int>(CreatureMode::Attack1) + number), context);
    }
    return true;
  case CreatureMode::Recover:
    if (m_isOver)
      Enter(CreatureMode::Idle, context);
    return true;
  case CreatureMode::Seize: {
    const bool hasThrown = m_modeTime - kStep >= kThrowsAfter;
    if (!hasThrown && m_modeTime >= kThrowsAfter && prey) {
      Event hurt{Event::Kind::Hurt};
      hurt.amount = m_settings->touchDamage;
      hurt.isThrown = true;
      hurt.push = Direction(Flat(prey->position - position), Forward()) * m_settings->throwsBack + Vector{0, m_settings->throwsUp, 0};
      context.events.push_back(hurt);
    }
    if (m_isOver && hasThrown) {
      Enter(CreatureMode::GoIn, context);
      m_ignoring = Draw(context.random, m_settings->ignore);
    }
    return true;
  }
  case CreatureMode::Die: return false;
  default:
    if (!IsBite(m_mode))
      Enter(CreatureMode::Hide, context);
    else if (m_modeTime > 0.5f)
      Enter(CreatureMode::Recover, context);
    return true;
  }
}

} // namespace vexxed
