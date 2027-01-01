// The boss Yabu in his last form, on the pillars of the citadel.
//
// First he makes wraiths once more. Then he stands on a pillar and throws a big ball of fire, which follows Vexx. Vexx must strike it back
// at the pillar, which falls, and so on. When no pillar stands, the ball must hit Yabu himself. The rules follow CNormalYabu2 in Yabu.cpp
// of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr float kBallRadius = 1.42f, kLeavesHand = 1.366667f; // seconds of his animation
constexpr float kReach = 10; // nobody comes closer to him, when no pillar stands

} // namespace

void Creature::SetPillars(const std::array<Vector, kYabuPoints>& tops) {
  m_last.tops = tops;
  m_last.stands.fill(true);
}

void Creature::HearLastOrder(std::string_view message) {
  LastStand& last = m_last;
  if (message == "Whatever") {
    last.ordered = CreatureMode::Reappear;
  } else if (message == "Whatever2" || message == "cutscene3skipped") {
    last.missesAmulet = false;
    last.waitsForWraiths = true;
    last.ordered = m_isAwake ? CreatureMode::SummonWraiths : CreatureMode::Reappear;
  } else if (message == "RaisePillar") {
    last.mustRaise = true;
  } else if (message == "mode: disappear") {
    last.ordered = CreatureMode::Disappear;
  } else if (!message.starts_with(kModeMessage)) {
    HearOrder(message);
  }
  m_isAwake = m_isAwake || last.ordered != CreatureMode::None;
}

bool Creature::HasPillars() const { return std::find(m_last.stands.begin(), m_last.stands.end(), true) != m_last.stands.end(); }

void Creature::EnterLastYabu(Context& context) {
  LastStand& last = m_last;
  m_aim.reset();
  switch (m_mode) {
  case CreatureMode::Disappear:
    if (!last.waitsForWraiths && last.isRaised && last.pillar < last.stands.size())
      last.stands[last.pillar] = false;
    if (m_yabu.hiddenFor < 0)
      m_yabu.hiddenFor = 0.5f;
    break;
  case CreatureMode::Reappear: {
    if (last.makesWraiths) {
      last.pillar = 1;
      position = {last.tops[1][0], m_home[1], last.tops[1][2]};
    } else if (HasPillars()) {
      do
        last.pillar = std::min(static_cast<std::size_t>(Draw(context.random, 0, static_cast<float>(last.stands.size()))), last.stands.size() - 1);
      while (!last.stands[last.pillar]);
      position = last.tops[last.pillar];
    } else {
      const Vector place = PlaceToReappear(context);
      position = {place[0], m_home[1], place[2]};
    }
    const Vector out = Flat(position - m_ring.middle);
    yaw = std::atan2(out[0], out[2]); // he looks to the middle
    break;
  }
  case CreatureMode::SummonColumn: last.isRaised = true; break;
  case CreatureMode::ThrowBig: last.ball = LastStand::Ball::None; break;
  case CreatureMode::Inhibit: m_heldFor = 0; break;
  default: break;
  }
}

void Creature::BurstBall(Context& context) {
  if (std::exchange(m_last.ball, LastStand::Ball::None) != LastStand::Ball::None)
    context.events.push_back({Event::Kind::Bursts});
}

// CYabuBigFireball::Update
void Creature::FlyBall(Context& context) {
  using Ball = LastStand::Ball;
  LastStand& last = m_last;
  const Prey& prey = *context.prey;
  constexpr float kSpeed = 37.5f, kLastSpeed = 7, kFar = 30, kPasses = 5;
  if (last.ball == Ball::None || last.ball == Ball::InHand)
    return;
  float speed = kSpeed;
  Vector goal = last.goal;
  if (last.ball == Ball::Follows) {
    if (Length(last.place - prey.position) < kPasses) { // now it flies straight on
      last.ball = Ball::Passes;
      last.goal = goal = last.place + Direction(last.place - last.before, Forward()) * 1000;
    } else {
      goal = prey.position;
      if (HasPillars()) { // down at once, and then level
        const float above = last.place[1] - prey.position[1];
        goal[1] = last.place[1] - above * above * above * 0.2f;
      }
    }
  } else if (last.ball == Ball::Back && !HasPillars()) {
    speed = kLastSpeed;
  }
  if ((last.ball == Ball::Passes || last.ball == Ball::Away) && Length(last.place - m_ring.middle) > kFar)
    return BurstBall(context);

  const Vector way = goal - last.place;
  const float distance = Length(way);
  const Vector step = Direction(way, Forward()) * std::min(speed * kStep, distance);
  last.before = last.place;
  if (last.ball == Ball::Back) {
    last.place = last.place + step;
    constexpr float kHits = 1;
    if (distance > kHits + kBallRadius)
      return;
    BurstBall(context);
    if (HasPillars()) {
      if (last.pillar < last.stands.size() && last.stands[last.pillar] && last.isRaised) {
        Event event{Event::Kind::Topples};
        event.amount = static_cast<float>(last.pillar);
        context.events.push_back(event);
        last.stands[last.pillar] = false;
      }
    } else {
      health = 0;
      Enter(CreatureMode::Die, context);
    }
    return;
  }
  constexpr float kBody = 0.3f, kHalf = 0.3f, kHitsAt = 0.6f; // the ball feels smaller than it looks when it hits the ground
  // The pillars do not stop it before Vexx strikes it.
  constexpr float kPillar = 2;
  const bool isInPillar = std::any_of(last.tops.begin(), last.tops.end(), [&](const Vector& top) {
    return last.place[1] > top[1] + kBallRadius && FlatDistance(last.place, top) < kPillar + kBallRadius;
  });
  const auto wall = isInPillar ? std::nullopt : context.world->FindHit(last.place, step, kHitsAt);
  last.place = last.place + step * (wall ? wall->fraction : 1);
  Vector toPrey = prey.position - last.place;
  toPrey[1] = std::max(std::fabs(toPrey[1]) - kHalf, 0.0f);
  if (last.ball != Ball::Away && prey.isThere && Length(toPrey) < kBallRadius + kBody) {
    if (prey.canBeHurt) {
      Event event{Event::Kind::Hurt};
      event.amount = 1;
      context.events.push_back(event);
    }
    return BurstBall(context);
  }
  if (wall && std::fabs(Dot(wall->normal, Direction(step, {}))) > 0.3f)
    BurstBall(context);
}

// HandleAttackFromPlayer of the ball
bool Creature::StrikeBall(const Blow& blow, const Prey& prey, Context& context) {
  using Ball = LastStand::Ball;
  LastStand& last = m_last;
  if (last.ball != Ball::Follows && last.ball != Ball::Passes)
    return false;
  const Vector way = blow.to - blow.from;
  const float along = Dot(way, way), at = along > 0 ? std::clamp(Dot(last.place - blow.from, way) / along, 0.0f, 1.0f) : 0;
  if (Length(last.place - (blow.from + way * at)) > blow.radius + kBallRadius)
    return false;
  m_lastBlow = blow.number;
  const bool hasPillars = HasPillars();
  const Vector goal = hasPillars ? last.tops[last.pillar] : position;
  constexpr float kTooNear = 3, kSide = 30 * kRadians;
  if (blow.kind == AttackKind::Kick || blow.kind == AttackKind::Pound || FlatDistance(last.place, goal) <= kTooNear)
    return BurstBall(context), true;
  // It is between Vexx and the goal, and he looks there.
  const Vector ahead{-std::sin(prey.yaw), 0, -std::cos(prey.yaw)};
  const Vector toGoal = Direction(Flat(goal - last.place), ahead), toPrey = Direction(Flat(prey.position - last.place), ahead * -1);
  const bool canReach = !hasPillars || (last.stands[last.pillar] && last.isRaised);
  if (canReach && Dot(toPrey, toGoal) < std::cos(120 * kRadians) && Dot(ahead, Direction(Flat(goal - prey.position), ahead)) > std::cos(45 * kRadians)) {
    last.ball = Ball::Back;
    last.goal = goal + Vector{0, 0.5f, 0};
    if (!hasPillars) { // the last one
      Event event{Event::Kind::Says};
      event.name = "YabuKilled";
      context.events.push_back(event);
      LetGo(context);
      Enter(CreatureMode::DeathReaction, context);
    }
    return true;
  }
  // A wrong hit does not send it away from him: it flies on past him, a little to the side, and does not hurt him any more.
  last.ball = Ball::Away;
  const float s = std::sin(kSide), c = std::cos(kSide);
  const Vector past = (prey.position - last.place) * 100;
  last.goal = last.place + Vector{c * past[0] + s * past[2], past[1], c * past[2] - s * past[0]};
  return true;
}

// Taunts once after each hit.
void Creature::WatchAsLastYabu(Context& context) {
  if (m_last.waitsForWraiths && m_yabu.servants == 0)
    Enter(CreatureMode::Scream, context);
  else if (context.prey->canBeHurt)
    m_yabu.canTaunt = true;
  else if (std::exchange(m_yabu.canTaunt, false))
    Enter(CreatureMode::Taunt, context);
}

bool Creature::AdvanceLastYabu(Context& context) {
  using Ball = LastStand::Ball;
  constexpr float kHolds = 1.25f, kWaits = 2;
  LastStand& last = m_last;
  const Prey* const prey = context.prey;
  if (!m_isAwake || !prey)
    return true;
  if (std::exchange(m_yabu.summonsRight, false))
    SummonBeside(1, context);
  if (std::exchange(m_yabu.summonsLeft, false))
    SummonBeside(-1, context);
  if (std::exchange(last.mustRaise, false) && last.pillar < last.stands.size()) {
    Event event{Event::Kind::Raises};
    event.amount = static_cast<float>(last.pillar);
    context.events.push_back(event);
  }
  FlyBall(context);
  if (m_mode == CreatureMode::Die)
    return false;
  if (m_mode == CreatureMode::DeathReaction)
    return true;
  if (const CreatureMode mode = std::exchange(last.ordered, CreatureMode::None); mode != CreatureMode::None)
    return Enter(mode, context), true;
  if (IsHolding() && (prey->breaksFree || !prey->isThere))
    LetGo(context);
  if (!prey->isThere) {
    if (m_mode != CreatureMode::Victory)
      Enter(CreatureMode::Victory, context);
    return true;
  }
  const bool canHold = !HasPillars() && m_mode != CreatureMode::ThrowBig && m_mode != CreatureMode::Inhibit && m_mode != CreatureMode::Disappear && m_mode != CreatureMode::Reappear;
  if (canHold && FlatDistance(prey->position, position) < kReach)
    return Enter(IsHolding() ? CreatureMode::Disappear : CreatureMode::Inhibit, context), true;

  switch (m_mode) {
  case CreatureMode::MissingAmulet:
    if (m_clipEnded)
      Enter(CreatureMode::Idle, context);
    break;
  case CreatureMode::Idle:
    if (!last.missesAmulet && m_modeTime > kWaits)
      Enter(last.makesWraiths ? CreatureMode::Point : CreatureMode::ThrowBig, context);
    break;
  case CreatureMode::Idle2:
    m_aim = prey->position;
    if (!last.waitsForWraiths && (last.ball == Ball::None || last.ball == Ball::Away)) // AdvanceIdle2Mode: he does not wait for the pillar to fall
      Enter(CreatureMode::ThrowBig, context);
    else
      WatchAsLastYabu(context);
    break;
  case CreatureMode::Point:
  case CreatureMode::Taunt:
    m_aim = prey->position;
    if (m_clipEnded)
      Enter(CreatureMode::Idle2, context);
    break;
  case CreatureMode::SummonWraiths:
    if (m_clipEnded)
      Enter(CreatureMode::SummonColumn, context);
    break;
  case CreatureMode::SummonColumn:
    if (m_clipEnded) {
      Enter(CreatureMode::Idle, context);
    } else if (!last.makesWraiths) { // nobody stands on the pillar
      constexpr float kNear = 8, kPush = 10;
      const Vector way = Flat(prey->position - last.tops[last.pillar]);
      if (const float distance = Length(way); distance < kNear) {
        Event event{Event::Kind::Pushed};
        event.push = Direction(way, Forward()) * (kPush * (1 - distance * distance / (kNear * kNear)));
        context.events.push_back(event);
      }
    }
    break;
  case CreatureMode::Scream:
    if (!m_clipEnded)
      break;
    last.makesWraiths = last.waitsForWraiths = false;
    Enter(CreatureMode::ThrowBig, context);
    break;
  case CreatureMode::ThrowBig:
    m_aim = prey->position;
    if (last.ball == Ball::None && m_clipTime < kLeavesHand && m_clipTime > kLeavesHand - 0.33f)
      last.ball = Ball::InHand;
    if (last.ball == Ball::InHand) {
      last.place = last.before = position + (m_parts.empty() ? Vector{0, 1, 0} : Turned(m_parts[0]));
      if (m_clipTime >= kLeavesHand)
        last.ball = Ball::Follows;
    }
    if (m_clipEnded)
      Enter(CreatureMode::Idle2, context);
    break;
  case CreatureMode::Inhibit:
    m_aim = prey->position;
    if (m_modeTime > kHolds)
      Enter(CreatureMode::Disappear, context);
    break;
  case CreatureMode::Disappear:
    if (!m_clipEnded)
      break;
    m_isHidden = true;
    if ((m_yabu.hiddenFor -= kStep) < 0)
      Enter(CreatureMode::Reappear, context);
    break;
  case CreatureMode::Reappear:
    if (!m_clipEnded)
      break;
    if (last.missesAmulet)
      Enter(CreatureMode::MissingAmulet, context);
    else if (!HasPillars())
      Enter(CreatureMode::ThrowBig, context);
    else
      Enter(last.waitsForWraiths ? CreatureMode::SummonWraiths : CreatureMode::SummonColumn, context);
    break;
  default: break;
  }
  return true;
}

} // namespace vexxed
