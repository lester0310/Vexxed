// The Mummy, in its own round arena. It rolls up into a ball that hunts Vexx, bounces after him at the edge of the arena, and unrolls again.
// If it has not hit him, it must rest, and only then he can hurt it: each second blow counts. Then it jumps, and falls on him.
//
// In the original the ball is another actor, which appears where the Mummy disappears. Here one creature has both forms.
// The rules follow CMummy and CMummyBall in Mummy.cpp of Vexx Decompiled.
#include "creature.hpp"
#include "creature_helpers.hpp"
#include "flying_things.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr float kPreyRadius = 0.3f, kPreyTop = 0.56f, kPreyBottom = -0.62f; // the body of Vexx, from his middle

// How near a point comes to a line
float Distance(const Vector& point, const Vector& from, const Vector& to) {
  const Vector way = to - from;
  const float length = Dot(way, way);
  const float part = length > 0 ? std::clamp(Dot(point - from, way) / length, 0.0f, 1.0f) : 0;
  return Length(point - (from + way * part));
}

} // namespace

bool Creature::IsRolling() const { return IsMummy() && (m_mode == CreatureMode::Attack || m_mode == CreatureMode::LockedOn || m_mode == CreatureMode::BallBounce); }

std::optional<Creature::Rolled> Creature::Ball() const {
  constexpr float kLift = 0.35f, kFades = 0.175f;
  if (!IsMummy() || IsHarmless())
    return std::nullopt;
  if (IsRolling())
    return Rolled{position, m_roller.angle};
  if (m_mode == CreatureMode::RollUp && m_roller.isShown)
    return Rolled{position + Vector{0, kLift, 0}, 0};
  if (m_mode == CreatureMode::Unroll && m_modeTime < kFades)
    return Rolled{position, 0};
  return std::nullopt;
}

std::optional<Vector> Creature::Cursor() const { return m_mode == CreatureMode::BallBounce ? std::optional(m_roller.cursor) : std::nullopt; }

// HealthLevel: 0 with full health, 1 after the first blow, 2 after the second one
std::size_t Creature::RollLevel() const {
  const int left = static_cast<int>(std::ceil(health));
  return static_cast<std::size_t>(std::clamp(3 - left, 0, 2));
}

// CBaseMummy::HandleHey: only what is said about Vexx counts, not about its own ball or anybody else in the arena.
void Creature::HearMummy(std::string_view message, bool isAboutVexx) {
  if (message == "Entered" && isAboutVexx)
    m_roller.isPreyInside = true;
  else if (message == "Exited" && isAboutVexx)
    m_roller.isPreyInside = false;
  else if (message == "StartFadeIn") // its animation says that
    m_roller.mustShow = true;
}

void Creature::SayAsMummy(std::string_view mummy, std::string_view ball, Context& context) {
  Event event{Event::Kind::Says};
  event.name = mummy;
  if (!mummy.empty())
    context.events.push_back(event);
  event.kind = Event::Kind::BallSays;
  event.name = ball;
  context.events.push_back(event);
}

void Creature::EnterMummy(CreatureMode before, Context& context) {
  constexpr float kLift = 0.35f;
  Roller& roller = m_roller;
  const Prey* const prey = context.prey;
  m_isHidden = IsRolling();
  m_aim.reset();
  switch (m_mode) {
  case CreatureMode::Taunt:
  case CreatureMode::SlamAttackLand:
    if (prey)
      m_aim = prey->position;
    break;
  case CreatureMode::SlamAttackJump:
    roller.overTarget = -1;
    if (prey)
      m_aim = prey->position;
    break;
  case CreatureMode::RollUp: roller.isShown = roller.mustShow = false; break;
  case CreatureMode::Attack: // EnterAttackMode
    if (before == CreatureMode::RollUp) {
      position = position + Vector{0, kLift, 0};
      roller.before = position;
      roller.bounces = 0;
    }
    if (roller.left < 0) {
      const CreatureSettings::Rolling& rolls = m_settings->rolls;
      roller.left = rolls.times[RollLevel()] + Draw(context.random, -rolls.varies[RollLevel()], rolls.varies[RollLevel()]);
      roller.angle = 0;
    }
    velocity = {};
    break;
  case CreatureMode::LockedOn: { // EnterLockedOnMode: past him, or straight on
    constexpr float kPast = 1.5f, kFar = 100;
    if (std::exchange(roller.keepsWay, false) || !prey)
      m_aim = position + Direction(Flat(position - roller.before), Forward()) * kFar;
    else
      m_aim = prey->position + (prey->position - position) * kPast;
    break;
  }
  case CreatureMode::BallBounce: StartBounce(context); break;
  case CreatureMode::Die: velocity = {}; break;
  default: break;
  }
}

// EnterBounceMode: it jumps to where Vexx will be, or back into the arena.
void Creature::StartBounce(Context& context) {
  constexpr float kMargin = -1, kAhead = 0.75f, kHeight = 9, kSeconds = 1, kCursorLift = 0.75f;
  Vector goal = (m_ring.middle + position) * 0.5f;
  if (const Prey* const prey = context.prey; prey && m_roller.isPreyInside) {
    if (const Vector next = prey->position + Flat(m_roller.preyRuns) * kAhead; EdgeDistance(next) < kMargin)
      goal = next;
    else if (EdgeDistance(prey->position) < kMargin)
      goal = prey->position;
  }
  goal[1] = m_ring.middle[1];
  m_roller.cursor = goal + Vector{0, kCursorLift, 0};
  const Vector way = goal - position;
  velocity = SpeedToReach(way, kSeconds, kGravity * m_settings->gravity);
  if (const float up = SpeedToRise(way, kHeight, kGravity * m_settings->gravity); up > 0)
    velocity[1] = up;
  yaw = way[0] == 0 && way[2] == 0 ? yaw : std::atan2(-way[0], -way[2]);
  onGround = false;
}

// TransformBackIntoMummy
void Creature::Unroll(Context& context) {
  m_roller.left = -1;
  velocity = {};
  Enter(CreatureMode::Unroll, context);
  SayAsMummy("FadeIn", "FadeOut", context);
}

bool Creature::AdvanceMummy(Context& context) {
  Roller& roller = m_roller;
  const Prey& prey = *context.prey;
  roller.preyRuns = (prey.position - roller.preyBefore.value_or(prey.position)) * (1 / kStep);
  roller.preyBefore = prey.position;
  if (m_clipEnded && m_clip && !m_clip->repeats && m_mode != CreatureMode::Die)
    context.events.push_back({Event::Kind::Ended});
  switch (m_mode) {
  case CreatureMode::Idle:
    if (constexpr float kWaits = 2.5f; prey.isThere && roller.isPreyInside && m_modeTime > kWaits)
      Enter(CreatureMode::Taunt, context);
    return true;
  case CreatureMode::Taunt:
    m_aim = prey.position;
    if (m_clipEnded) {
      roller.hasHit = false;
      Enter(prey.isThere ? CreatureMode::RollUp : CreatureMode::Idle, context);
    }
    return true;
  case CreatureMode::RollUp:
    if (std::exchange(roller.mustShow, false)) {
      roller.isShown = true;
      SayAsMummy("FadeOut", "FadeIn", context);
    }
    if (m_clipEnded)
      Enter(CreatureMode::Attack, context);
    return true;
  case CreatureMode::Unroll:
    if (m_clipEnded)
      Enter(roller.hasHit ? CreatureMode::Taunt : CreatureMode::Recover, context);
    return true;
  case CreatureMode::Recover:
    if (m_modeTime >= m_left)
      Enter(CreatureMode::SlamAttackJump, context);
    return true;
  case CreatureMode::Stunned:
    if (m_clipEnded)
      Enter(CreatureMode::SlamAttackJump, context);
    return true;
  case CreatureMode::SlamAttackJump: {
    constexpr float kTurns = 0.4f, kInside = -5, kFromMiddle = 5, kWaits = 0.1f;
    m_aim = m_modeTime > kTurns ? std::nullopt : std::optional(prey.position);
    if (!m_clipEnded)
      return true;
    if (roller.overTarget < 0) { // high above him, but not at the edge
      roller.overTarget = 0;
      const Vector goal = EdgeDistance(prey.position) < kInside ? prey.position : m_ring.middle + Direction(Flat(prey.position - m_ring.middle), Forward()) * kFromMiddle;
      position = {goal[0], position[1], goal[2]};
    } else if ((roller.overTarget += kStep) > kWaits) {
      Enter(CreatureMode::SlamAttackLand, context);
    }
    return true;
  }
  case CreatureMode::SlamAttackLand:
    m_aim = PassesPrey() ? std::optional(prey.position) : std::nullopt;
    if (m_clipEnded)
      Enter(CreatureMode::Taunt, context);
    return true;
  case CreatureMode::Attack:
  case CreatureMode::LockedOn:
  case CreatureMode::BallBounce: AdvanceBall(context); return true;
  default: return false;
  }
}

// Update of CMummyBall and its modes
void Creature::AdvanceBall(Context& context) {
  constexpr float kNear = 3, kAhead = 22.5f * kRadians, kReached = 0.5f, kEdge = -1.2f, kThin = 0.1f;
  Roller& roller = m_roller;
  const Prey& prey = *context.prey;
  const Vector way = Direction(Flat(position - roller.before), Forward());
  if (m_mode == CreatureMode::BallBounce) {
    constexpr float kRises = 0.4f;
    constexpr int kBounces = 3;
    if (m_modeTime <= kRises || !onGround)
      return;
    SayAsMummy({}, "hitg", context);
    if (roller.hasHit)
      return Unroll(context);
    if (++roller.bounces < kBounces)
      return Enter(CreatureMode::BallBounce, context);
    roller.bounces = 0;
    return Enter(CreatureMode::Attack, context);
  }
  if ((roller.left -= kStep) <= 0) {
    roller.hasHit = false;
    return Unroll(context);
  }
  const CreatureSettings::Rolling& rolls = m_settings->rolls;
  if (EdgeDistance(position) > kEdge && !context.world->FindHit(position + way * rolls.looksAhead, {0, -rolls.looksDown, 0}, kThin))
    return Enter(CreatureMode::BallBounce, context);
  if (m_mode == CreatureMode::Attack) {
    m_aim = prey.position;
    if (FlatDistance(prey.position, position) < kNear && std::fabs(AngleTo(prey.position)) < kAhead)
      Enter(CreatureMode::LockedOn, context);
  } else if (!m_aim || FlatDistance(*m_aim, position) <= kReached) { // near the edge it goes on
    const float middle = Dot(position - m_ring.middle, position - m_ring.middle), edge = EdgeDistance(position);
    roller.keepsWay = middle / (edge * edge + middle) > 0.3f;
    Enter(roller.keepsWay ? CreatureMode::LockedOn : CreatureMode::Attack, context);
  }
}

// It rolls where it looks, and follows the ground.
void Creature::RollOn(const SolidWorld& world) {
  constexpr float kHeavier = 2.6f, kTurn = 15 * kRadians, kSkin = 0.002f, kStepUp = 0.5f; // SetGravityEffect, Motion()->m_turnSpeeds.x
  const CreatureSettings::Rolling& rolls = m_settings->rolls;
  Roller& roller = m_roller;
  roller.before = position;
  roller.angle = std::remainder(roller.angle - kTurn, 2 * kPi);
  const bool isInAir = m_mode == CreatureMode::BallBounce;
  if (isInAir)
    onGround = false;
  velocity[1] -= kGravity * m_settings->gravity * (isInAir ? kHeavier : 1) * kStep;
  Vector side = Flat(velocity) * kStep;
  if (!isInAir) {
    if (m_aim) {
      const float most = rolls.turns[RollLevel()] * kRadians * kStep;
      yaw = std::remainder(yaw + std::clamp(AngleTo(*m_aim), -most, most), 2 * kPi);
    }
    side = Forward() * (rolls.moves[RollLevel()] * kStep);
  }
  const Vector over = {0, isInAir ? 0 : kStepUp, 0}; // so high a rim does not stop it
  position = world.Slide(position + over, side, rolls.radius) - over;
  if (velocity[1] > 0) {
    position[1] += velocity[1] * kStep;
    return;
  }
  // As with the others, a smaller ball looks for the ground, so that a wall does not matter.
  const float small = rolls.radius * 0.6f, lift = rolls.radius * 0.5f + over[1], reach = onGround ? 0.5f : 0;
  const float down = std::max(-velocity[1] * kStep, reach);
  const auto hit = world.FindHit(position + Vector{0, lift - (rolls.radius - small), 0}, {0, -(lift + down), 0}, small);
  if (hit && hit->normal[1] > 0.3f) {
    position[1] -= hit->fraction * (lift + down) - lift - kSkin;
    velocity = {};
    onGround = true;
    groundTypes = hit->types;
    m_fallTime = 0;
  } else {
    position[1] += velocity[1] * kStep;
    onGround = false;
    m_fallTime += kStep;
  }
}

// Vexx goes through it from its jump until it has landed.
bool Creature::PassesPrey() const {
  constexpr float kFrom = 0.4f, kUntil = 0.2f;
  return (m_mode == CreatureMode::SlamAttackJump && m_modeTime > kFrom) || (m_mode == CreatureMode::SlamAttackLand && m_modeTime <= kUntil);
}

// HandleCollisionWithPlayer of CMummyBall
void Creature::TouchWithBall(Context& context) {
  const Prey& prey = *context.prey;
  const CreatureSettings::Rolling& rolls = m_settings->rolls;
  const Vector low = prey.position + Vector{0, kPreyBottom + kPreyRadius, 0}, high = prey.position + Vector{0, kPreyTop - kPreyRadius, 0};
  if (!prey.isThere || m_roller.hasHit || Distance(position, low, high) > rolls.radius + kPreyRadius + 0.02f)
    return;
  context.events.push_back({Event::Kind::Touched});
  Event hurt{Event::Kind::Hurt};
  hurt.amount = rolls.damage;
  hurt.isThrown = true;
  hurt.push = Direction(Flat(prey.position - position), Forward()) * rolls.throwsBack + Vector{0, rolls.throwsUp, 0};
  if (prey.canBeHurt)
    context.events.push_back(hurt);
  m_roller.hasHit = true;
  if (m_mode != CreatureMode::BallBounce)
    Unroll(context);
}

// HandleAttackFromPlayer: only while it rests, or is still stunned from that
void Creature::TakeAsMummy(const Blow& blow, Context& context) {
  const bool isWeak = m_mode == CreatureMode::Recover || m_mode == CreatureMode::Stunned;
  const bool counts = isWeak && m_roller.feelsNext;
  if (isWeak)
    m_roller.feelsNext = !counts;
  const float damage = counts ? blow.damage * m_settings->damage[static_cast<std::size_t>(blow.kind)] : 0;
  health -= damage;
  context.events.push_back({Event::Kind::Hit, CreatureMode::None, CreatureMode::None, blow.kind, damage});
  if (health <= 0)
    Enter(CreatureMode::Die, context);
  else if (m_mode == CreatureMode::Recover)
    Enter(CreatureMode::Stunned, context);
}

} // namespace vexxed
