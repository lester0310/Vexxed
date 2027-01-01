#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr float kGround = 0.5f; // CGroundInfo::m_lowestNormal of what steps: it stands on slopes of up to 60 degrees
constexpr float kWalkable = 0.70710678f; // height of the direction of a slope of 45 degrees
constexpr float kArrived = 0.5f;
constexpr float kPreyRadius = 0.3f, kPreyTop = 0.56f, kPreyBottom = -0.62f; // the body of Vexx, from his middle

float ModAngle(float angle) { return std::remainder(angle, 2 * kPi); }
float Toward0(float value, float step) { return value > 0 ? std::max(value - step, 0.0f) : std::min(value + step, 0.0f); }
Vector Slower(const Vector& v, float step) {
  const float speed = Length(v);
  return speed > step ? v * ((speed - step) / speed) : Vector{};
}

// The place of an animation's way at a part of it, from 0 to 1
Vector At(const std::vector<Vector>& way, float part) {
  if (way.size() < 2)
    return {};
  const float at = std::clamp(part, 0.0f, 1.0f) * static_cast<float>(way.size() - 1);
  const std::size_t first = std::min(static_cast<std::size_t>(at), way.size() - 2);
  return way[first] + (way[first + 1] - way[first]) * (at - static_cast<float>(first));
}

// How near a point comes to one that moves in a straight line
float Distance(const Vector& point, const Vector& from, const Vector& to) {
  const Vector way = to - from;
  const float length = Dot(way, way);
  const float part = length > 0 ? std::clamp(Dot(point - from, way) / length, 0.0f, 1.0f) : 0;
  return Length(point - (from + way * part));
}

} // namespace

Creature::Creature(const CreatureSettings& settings, const Vector& place, float startYaw, Random& random)
    : position(place), yaw(startYaw), health(settings.health), m_settings(&settings), m_home(place), m_homeYaw(startYaw) {
  Events none;
  Context context{nullptr, nullptr, random, none};
  if (m_settings->species == Species::Sliph)
    Enter(CreatureMode::Hide, context);
  else if (IsGhost())
    Enter(CreatureMode::Patrol, context);
  else
    EnterFirst({CreatureMode::Idle, CreatureMode::Patrol}, context);
  // They must not all move in step.
  if (m_clip)
    m_clipTime = Draw(random, 0, m_clip->length * 0.9f);
}

void Creature::MoveTo(const Vector& place) {
  position = m_home = place;
  velocity = m_carried = {};
  m_aim.reset();
}

void Creature::EndCarry() { position = position + std::exchange(m_carried, {}); }

Vector Creature::Turned(const Vector& v) const {
  const float s = std::sin(yaw), c = std::cos(yaw);
  return {c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]};
}
Vector Creature::Forward() const { return {-std::sin(yaw), 0, -std::cos(yaw)}; }

float Creature::Draw(Random& random, float low, float high) const { return low + (high - low) * std::generate_canonical<float, 24>(random); }
float Creature::Draw(Random& random, const CreatureSettings::Seconds& seconds) const {
  return seconds.IsUnlimited() ? -1 : std::max(seconds.least + Draw(random, 0, seconds.more), 0.0f);
}

float Creature::AngleTo(const Vector& place) const {
  const Vector way = place - position;
  return way[0] == 0 && way[2] == 0 ? 0 : ModAngle(std::atan2(-way[0], -way[2]) - yaw);
}

// ----- What it does -----

bool Creature::IsStunned() const {
  return m_mode == CreatureMode::Stunned || m_mode == CreatureMode::StunnedFar || m_mode == CreatureMode::StunnedHigh ||
         m_mode == CreatureMode::StunnedByFury;
}

void Creature::StartClip(Random& random) {
  const auto& clips = m_settings->ClipsOf(m_mode == CreatureMode::StunnedByFury ? CreatureMode::Stunned : m_mode);
  m_clip = nullptr;
  m_clipTime = 0;
  float all = 0;
  for (const auto& clip : clips)
    all += clip.chance;
  float drawn = Draw(random, 0, all);
  for (const auto& clip : clips) {
    m_clip = &clip;
    drawn -= clip.chance;
    if (drawn < 0)
      break;
  }
}

void Creature::Enter(CreatureMode mode, Context& context) {
  const CreatureMode before = m_mode;
  // CCreature::SetMode and EnterStunnedMode
  const auto counts = [](CreatureMode one) { return one == CreatureMode::Stunned || one == CreatureMode::StunnedFar || one == CreatureMode::StunnedHigh; };
  if (!counts(mode))
    m_stunCount = 0;
  else if (mode == CreatureMode::Stunned)
    ++m_stunCount;
  else if (!counts(before))
    m_stunCount = 1;
  m_mode = mode;
  if (before == CreatureMode::Attack && LeapsAtPrey())
    pitch = 0;
  if (before == CreatureMode::Hide)
    m_looksAway = false;
  if (mode != CreatureMode::Flank && (mode != CreatureMode::Approach || before != CreatureMode::Flank))
    m_circles = 0;
  m_attacksNext = false;
  m_modeTime = 0;
  m_isOver = m_clipEnded = false;
  m_blocked = 0;
  m_hasHit = m_isHidden = m_isLeaping = false;
  m_clipSpeed = 1;
  m_flight = nullptr;
  m_flightTime = 0;
  StartClip(context.random);
  const CreatureSettings& s = *m_settings;
  switch (mode) {
  case CreatureMode::Idle: m_left = Draw(context.random, s.idle); break;
  case CreatureMode::Patrol: m_left = Draw(context.random, s.patrolling); break;
  case CreatureMode::Alert: m_left = Draw(context.random, s.alert); break;
  case CreatureMode::Approach:
    m_left = Draw(context.random, s.approach);
    if (!s.approaching.empty())
      m_flight = &s.approaching[context.random() % s.approaching.size()];
    break;
  case CreatureMode::Attack:
    m_left = Draw(context.random, s.attack);
    ++m_attacks;
    m_taunts = 0;
    break;
  case CreatureMode::Evade:
    m_left = Draw(context.random, s.evade);
    m_circlesShortly = s.circlesFor > 0 && (s.species != Species::Hulk || Happens(context.random, 2.0f / 3)); // one of its three is empty
    break;
  case CreatureMode::Flank:
    m_left = Draw(context.random, s.flank);
    m_circlesShortly = s.circlesFor > 0 && s.species != Species::Flymbee; // it cannot go from there to Approach
    break;
  case CreatureMode::StunnedByFury: m_clipSpeed = 2; [[fallthrough]];
  case CreatureMode::Stunned: m_left = Draw(context.random, s.stunned); break;
  case CreatureMode::Recover: m_left = Draw(context.random, s.recover); break;
  case CreatureMode::Taunt: m_left = Draw(context.random, s.taunt); ++m_taunts; break;
  case CreatureMode::Retreat: m_left = Draw(context.random, s.retreat); break;
  case CreatureMode::TurnAway: m_left = 0.5f; break;
  case CreatureMode::Charge: m_left = 5; break;
  case CreatureMode::Hide:
    if (s.species == Species::Sliph)
      m_left = Draw(context.random, s.hidden);
    break;
  default: m_left = -1; break;
  }
  if (mode == CreatureMode::Idle || mode == CreatureMode::Retreat)
    m_attacks = m_taunts = 0;
  const Vector start = position;
  switch (mode) {
  case CreatureMode::Patrol: m_aim = PlaceToPatrol(context.random); break;
  case CreatureMode::Return: m_aim = m_commanded.value_or(m_home); break;
  case CreatureMode::Evade: EnterEvade(context); break;
  case CreatureMode::Retreat:
    if (context.prey) {
      Calm(Draw(context.random, s.ignore));
      m_retreatTargetDistance = s.retreatDistance > 0 ? std::max(s.retreatDistance + Draw(context.random, -s.retreatDistanceVariation, s.retreatDistanceVariation), 0.1f) : 1.0f;
      m_aim = PlaceToRetreat(*context.prey);
    }
    break;
  case CreatureMode::Charge: // it runs on, past him
    if (context.prey)
      m_aim = start + Flat(context.prey->position - start) * 2.5f;
    break;
  case CreatureMode::Idle:
  case CreatureMode::Die: m_aim.reset(); break;
  case CreatureMode::StunnedFar:
  case CreatureMode::StunnedHigh: m_aim.reset(); break;
  case CreatureMode::Stunned:
  case CreatureMode::StunnedByFury: m_heldOn = 0; m_aim.reset(); break;
  default: break;
  }
  EnterOwn(before, context);
  context.events.push_back({Event::Kind::ModeChange, before, mode});
}

void Creature::EnterFirst(std::initializer_list<CreatureMode> modes, Context& context) {
  for (const CreatureMode mode : modes)
    if (const CreatureMode own = OwnMode(mode, context); m_settings->Can(own))
      return Enter(own, context);
  Enter(CreatureMode::Idle, context);
}

void Creature::Calm(float seconds) { m_ignoring = std::max(m_ignoring, seconds); }

void Creature::Notice(Context& context) {
  const bool waits = m_settings->species == Species::Krunk || m_settings->species == Species::Snuffle || (m_settings->species == Species::BlastBug && !isPaired);
  if (waits && context.prey && !context.prey->canBeHurt)
    return;
  m_excitement = 1;
  if (context.prey)
    FollowPrey(*context.prey);
  EnterFirst({CreatureMode::Alert, CreatureMode::Approach, CreatureMode::Attack}, context);
}

// EnterEvadeOrNextBestMode and EnterEvade: it jumps back, and then attacks
void Creature::Evade(Context& context) {
  if (!m_settings->Can(CreatureMode::Evade) || !Happens(context.random, m_settings->evadeChance))
    return EnterFirst({CreatureMode::Attack, CreatureMode::Return}, context);
  Enter(CreatureMode::Evade, context);
}

bool Creature::Sees(const Prey* prey) const {
  if (!prey || Ignores(prey))
    return false;
  constexpr float kFar = 20;
  const Vector way = prey->position - position;
  if (Length(way) > (prey->isSneaking ? kFar / 2 : kFar))
    return false;
  // It feels him all around. Only what is too high above or below it, it does not see. The files have an angle to the sides, too, but nothing reads it.
  const float angle = m_settings->sight.At(m_excitement) * kRadians;
  return m_excitement > 0 || angle >= kPi || std::fabs(std::atan2(way[1], Length(Flat(way)))) <= angle / 2;
}

// DetectPlayerAttack, only while it comes for him. Yabu's Guards and Shadow Minions have rules of their own.
bool Creature::Dodges(const Context& context) {
  const CreatureSettings& s = *m_settings;
  if (s.evadeChance <= 0 || !s.Can(CreatureMode::Evade) || !context.prey ||
      (m_mode != CreatureMode::Alert && m_mode != CreatureMode::Approach && m_mode != CreatureMode::Flank))
    return false;
  const auto kind = static_cast<std::uint32_t>(context.prey->attackKind);
  if (kind == 0 || (s.evades != 0 && (s.evades >> (kind - 1) & 1) == 0))
    return false;
  return SeesAttack(context, s.evadeDistance > 0 ? s.evadeDistance : s.attackDistance > 0 ? s.attackDistance : 2);
}

Vector Creature::PlaceToPatrol(Random& random) {
  if (!m_route.points.empty())
    return NextOnRoute();
  const float most = m_settings->patrol.At(m_excitement) * 0.99f;
  const float distance = most * std::sqrt(Draw(random, 0, 1)), angle = Draw(random, 0, 2 * kPi);
  return m_home + Vector{std::cos(angle) * distance, 0, std::sin(angle) * distance};
}

// Those that fly want to be above his head, and higher before they attack.
void Creature::FollowPrey(const Prey& prey) {
  constexpr float kAbove = 0.7f;
  m_aim = prey.position;
  if (m_settings->flies && !m_settings->swims)
    (*m_aim)[1] += kPreyTop + (m_mode == CreatureMode::Approach || m_mode == CreatureMode::Flank ? m_settings->attackHeight : kAbove);
}

void Creature::AdvanceApproach(Context& context) {
  const CreatureSettings& s = *m_settings;
  const Prey* const prey = context.prey;
  if (Ignores(prey)) // CCreature::AdvanceApproachMode does not look at its clock: it follows him as long as it may
    return Enter(CreatureMode::Return, context);
  FollowPrey(*prey);
  const float angle = std::fabs(AngleTo(prey->position));
  const float distance = Length(Flat(prey->position - position));
  if (s.species == Species::Podling && m_modeTime > 2 && distance < 1)
    return Evade(context);
  if (s.species == Species::Hulk && !prey->canBeHurt)
    return EnterFirst({CreatureMode::Patrol}, context);
  if (!IsInReach(context) || (s.attackHeight > 0 && std::fabs(position[1] - (*m_aim)[1]) > 0.3f))
    return;
  if (s.species == Species::Hulk && angle > 45 * kRadians)
    return;
  if (s.species == Species::Podling && angle > 20 * kRadians)
    return;
  if (s.Can(CreatureMode::Flank) && m_attacks > 0 && Happens(context.random, prey->canBeHurt ? s.flankChance : 1))
    return Enter(CreatureMode::Flank, context);
  if (!prey->canBeHurt && s.species != Species::ShadowMinion) { // EnterAttackOrNextBestMode: it cannot hurt him now
    if (s.Can(CreatureMode::Taunt) && m_taunts == 0)
      return Enter(CreatureMode::Taunt, context);
    Calm(2);
    return EnterFirst({CreatureMode::Idle}, context);
  }
  EnterFirst({CreatureMode::Attack}, context);
}

void Creature::AdvanceAttack(Context& context) {
  const CreatureSettings& s = *m_settings;
  const Prey* const prey = context.prey;
  if (prey && !prey->isTarget) // CCreature::AdvanceAttackMode: a link has made him nobody's target
    return EnterFirst({CreatureMode::Idle, CreatureMode::Patrol}, context);
  if (s.species == Species::Puggle) { // it runs to him, and then as fast as it can
    if (Ignores(prey))
      return Enter(CreatureMode::Return, context);
    FollowPrey(*prey);
    constexpr float kNear = 1.5f;
    if (Length(Flat(prey->position - position)) < kNear + s.radius && std::fabs(AngleTo(prey->position)) < 15 * kRadians)
      EnterFirst({CreatureMode::Charge}, context);
    return;
  }
  if (prey && s.species != Species::Podling && s.species != Species::Hulk)
    FollowPrey(*prey);
  if (!m_isOver)
    return;
  if (m_hasHit && s.Can(CreatureMode::Taunt))
    return Enter(CreatureMode::Taunt, context);
  if (m_hasHit)
    Calm(2);
  EnterFirst({CreatureMode::Recover, CreatureMode::Retreat, CreatureMode::Return}, context);
}

// StunnedFar and StunnedHigh: it flies through the air until it lands.
void Creature::AdvanceInAir(Context& context) {
  constexpr float kLeast = 0.2f;
  if (!onGround || m_modeTime < kLeast)
    return;
  if (m_settings->flies && m_mode == CreatureMode::StunnedHigh) // it falls to the ground
    health = 0;
  if (health <= 0)
    return Enter(CreatureMode::Die, context);
  if (m_settings->flies)
    return EnterFirst({CreatureMode::Return}, context);
  EnterFirst({CreatureMode::StunRecover, CreatureMode::Recover, CreatureMode::Approach, CreatureMode::Attack, CreatureMode::Return}, context);
}

void Creature::Advance(Context& context) {
  const bool hasOwnRules = m_settings->species == Species::ShadowMinion || m_settings->species == Species::YabuGuard;
  if (!hasOwnRules && Dodges(context))
    return Enter(CreatureMode::Evade, context);
  if (AdvanceOwn(context))
    return;
  const Prey* const prey = context.prey;
  const bool canFollow = prey && !Ignores(prey);
  switch (m_mode) {
  case CreatureMode::Idle:
    if (Sees(prey))
      Notice(context);
    else if (m_settings->staysHome && Length(Flat(m_home - position)) > kArrived && m_settings->Can(CreatureMode::Return))
      Enter(CreatureMode::Return, context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Patrol}, context);
    break;
  case CreatureMode::Patrol:
    if (!m_route.points.empty())
      m_home = position;
    if (Sees(prey))
      Notice(context);
    else if (IsOutside(position, {m_settings->patrol.At(m_excitement) * 1.5f, 0}, true))
      EnterFirst({CreatureMode::Return}, context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Idle}, context);
    else if (!m_aim || Length(Flat(*m_aim - position)) < kArrived)
      m_aim = PlaceToPatrol(context.random);
    break;
  case CreatureMode::Alert:
    if (prey)
      FollowPrey(*prey);
    if (m_isOver)
      EnterFirst({CreatureMode::Approach, CreatureMode::Attack, CreatureMode::Return}, context);
    break;
  case CreatureMode::Approach: AdvanceApproach(context); break;
  case CreatureMode::Attack: AdvanceAttack(context); break;
  case CreatureMode::Charge:
    if (m_isOver || !m_aim || Length(Flat(*m_aim - position)) < kArrived || (prey && Dot(prey->position - position, Forward()) < 0)) {
      const bool isPast = prey && std::fabs(AngleTo(prey->position)) > 50 * kRadians;
      if (isPast && m_settings->Can(CreatureMode::Missed))
        Enter(CreatureMode::Missed, context);
      else
        EnterFirst({CreatureMode::Patrol}, context);
    }
    break;
  case CreatureMode::Missed: // it runs in a circle until it sees him again
    if (!canFollow || m_modeTime > 5) {
      EnterFirst({CreatureMode::Return}, context);
    } else {
      FollowPrey(*prey);
      if (std::fabs(AngleTo(*m_aim)) < 15 * kRadians)
        EnterFirst({CreatureMode::Patrol}, context);
    }
    break;
  case CreatureMode::Evade: AdvanceEvade(context); break;
  case CreatureMode::Flank: { // around him, at a certain distance
    if (!canFollow) {
      EnterFirst({CreatureMode::Return}, context);
      break;
    }
    const CreatureSettings& s = *m_settings;
    const float wanted = s.flankDistance > 0 ? s.flankDistance : s.attackDistance > 0 ? s.attackDistance : 3;
    FollowPrey(*prey);
    const Vector away = Flat(position - prey->position);
    const float distance = Length(away);
    constexpr float kMostPush = 3;
    if (distance < wanted * 0.9f)
      velocity = Direction(away, Forward() * -1) * std::clamp(wanted * 0.9f - distance, 0.0f, kMostPush) + Vector{0, velocity[1], 0};
    if (m_circlesShortly && m_modeTime >= s.circlesFor) // HandleEndOfAnimationOverlay
      EnterFirst({CreatureMode::Approach, CreatureMode::Return}, context);
    else if (m_isOver)
      EnterFirst({CreatureMode::Approach, CreatureMode::Return}, context);
    break;
  }
  case CreatureMode::Taunt:
    if (prey)
      FollowPrey(*prey);
    if (m_isOver)
      EnterFirst({canFollow ? CreatureMode::Approach : CreatureMode::Return, CreatureMode::Return}, context);
    break;
  case CreatureMode::StunnedByFury: { // AdvanceStunFuryMode
    constexpr float kLonger = 0.5f;
    if (!m_isOver)
      break;
    m_heldOn += kStep;
    if (m_heldOn <= kLonger)
      break;
    [[fallthrough]];
  }
  case CreatureMode::Stunned:
    if (m_isOver) {
      // CommonStunSetup forgets whom it hunts, and what stands stunned looks for nobody (IgnoreThisTarget). So one that does not
      // recover has to notice him again, as from idle, before it attacks. Held on his claws, it has found him again by then.
      const bool forgot = m_mode == CreatureMode::Stunned;
      if (health <= 0)
        Enter(CreatureMode::Die, context);
      else if (forgot)
        EnterFirst({CreatureMode::StunRecover, CreatureMode::Recover, CreatureMode::Idle, CreatureMode::Patrol, CreatureMode::Approach, CreatureMode::Attack,
                    CreatureMode::Return}, context);
      else
        EnterFirst({CreatureMode::StunRecover, CreatureMode::Recover, CreatureMode::Approach, CreatureMode::Attack, CreatureMode::Return}, context);
    }
    break;
  case CreatureMode::StunnedFar:
  case CreatureMode::StunnedHigh: AdvanceInAir(context); break;
  case CreatureMode::Recover:
  case CreatureMode::StunRecover:
    if (m_isOver)
      EnterFirst({canFollow ? CreatureMode::Approach : CreatureMode::Retreat, CreatureMode::Return}, context);
    break;
  case CreatureMode::Retreat: AdvanceRetreat(context); break;
  case CreatureMode::Return:
    if (m_commanded) {
      m_aim = *m_commanded;
      if (Length(Flat(*m_commanded - position)) < kArrived) {
        m_commanded.reset();
        EnterFirst({CreatureMode::Idle}, context);
      }
    } else if (Sees(prey))
      Notice(context);
    else if (Length(Flat(m_home - position)) < kArrived || m_modeTime > 20 || (m_modeTime >= 1 && !m_settings->staysHome && !IsOutside(position, m_settings->patrol, true)))
      EnterFirst({CreatureMode::Patrol}, context); // AdvanceReturnMode: only what stands still goes all the way; the others walk again where they may
    break;
  case CreatureMode::TurnAway:
    if (m_isOver) {
      EnterFirst({canFollow ? CreatureMode::Approach : CreatureMode::Patrol, CreatureMode::Patrol}, context);
      if (m_mode != CreatureMode::Approach)
        Calm(0.5f);
    }
    break;
  case CreatureMode::Die:
    if (m_isOver) {
      m_isGone = true;
      context.events.push_back({Event::Kind::Gone});
    }
    break;
  default:
    if (m_isOver)
      EnterFirst({CreatureMode::Idle}, context);
    break;
  }
}

// ----- Moving -----

// NavigateToTarget: from one way point to the next, until it is at the one that is nearest to its aim
void Creature::FollowWay() {
  m_wayPoint.reset();
  if (!m_settings->usesWays || !m_ways || m_ways->IsEmpty() || !m_aim)
    return;
  const std::size_t here = m_ways->Nearest(position), goal = m_ways->Nearest(*m_aim);
  if (here == goal)
    return m_way.clear();
  if (m_way.empty() || goal != m_wayGoal) {
    m_way = m_ways->FindWay(here, goal);
    m_wayGoal = goal;
  }
  if (m_way.empty()) // no way goes there
    return;
  m_wayPoint = (*m_ways)[m_way.front()].position;
  if (m_settings->flies)
    (*m_wayPoint)[1] = (*m_aim)[1];
  if (m_ways->IsAt(position, m_way.front()))
    m_way.erase(m_way.begin());
}

void Creature::Turn() {
  const bool mayTurn = m_aim && TurnsNow() && !IsStunned() && m_mode != CreatureMode::Die && m_mode != CreatureMode::StunRecover &&
                       !(m_mode == CreatureMode::Attack && (m_settings->species == Species::Podling || m_settings->species == Species::Hulk));
  if (!mayTurn)
    return;
  float most = m_settings->turnSpeed.At(m_excitement) * kRadians * kStep;
  if (m_settings->species == Species::Krunk && m_mode == CreatureMode::Alert)
    most *= 7;
  if (m_settings->species == Species::BoulderDasher && m_mode == CreatureMode::Attack)
    most *= 4;
  if (m_settings->species == Species::YabuGuard && m_mode == CreatureMode::Recover) // CYabuGuard::EnterRecoverMode
    most *= 1.5f;
  if (IsMonster())
    most = MonsterTurn() * kRadians * kStep;
  yaw = ModAngle(yaw + std::clamp(AngleTo(m_wayPoint.value_or(*m_aim)), -most, most));
}

// The settings of MoveTowardsTarget. These run and fly in curves, because they always go where they look.
bool Creature::GoesAhead() const {
  switch (m_settings->species) {
  case Species::Krunk:
  case Species::TikTok:
  case Species::GooBeast:
  case Species::MiniGooBeast:
  case Species::Rex:
  case Species::Shark:
  case Species::Whisper:
  case Species::Snicker:
  case Species::ShadowCreep:
  case Species::ShadowWraith:
  case Species::YabuWraith:
  case Species::YabuWraith2: return true;
  default: return false;
  }
}

// Other creatures that walk stand still until they almost look there.
bool Creature::MustTurnFirst(const Vector& way) const {
  constexpr float kFacing = 0.8f; // the cosine of the angle
  switch (m_settings->species) {
  case Species::Podling:
  case Species::Puggle:
  case Species::Hulk:
  case Species::ShadowMinion:
  case Species::Moddax:
  case Species::YabuGuard:
  case Species::Snuffle:
  case Species::HobbleTrod: break;
  default: return false;
  }
  return !m_settings->flies && Dot(Forward(), Direction(Flat(way), Forward())) <= kFacing;
}

// HandleRootTranslate, and the speed of MoveTowardsTarget. `before`: the time of its animation then
Vector Creature::Walk(float before) const {
  Vector walk{};
  if (m_isLeaping)
    return walk;
  if (m_clip && m_clip->length > 0) {
    const float from = before / m_clip->length, to = m_clipTime / m_clip->length;
    Vector step = At(m_clip->way, to) - At(m_clip->way, from);
    if (to < from) // it began again
      step = step + At(m_clip->way, 1) - At(m_clip->way, 0);
    if (m_clip->isBackwards)
      step = At(m_clip->way, 1 - to) - At(m_clip->way, 1 - from);
    if (!m_settings->flies)
      step[1] = 0;
    // The Hulk needs a while until it is fast.
    const float ramp = m_settings->species == Species::Hulk && m_mode == CreatureMode::Approach ? std::min(0.1f + 0.6f * m_modeTime, 1.25f) : 1;
    walk = Turned(step) * ramp;
  }
  // RampUpMovementMultiplier
  const float slowFor = m_mode == CreatureMode::Approach ? m_settings->approachRamp : m_mode == CreatureMode::Attack ? m_settings->attackRamp : 0;
  const float slowed = slowFor > 0 ? std::min(m_modeTime / slowFor, 1.0f) : 1;
  walk = walk * slowed;
  const bool wantsToMove = m_aim && MovesNow() && !IsStunned() && m_mode != CreatureMode::Die && m_mode != CreatureMode::Idle && m_mode != CreatureMode::Taunt &&
                           m_mode != CreatureMode::StunRecover;
  const float speed = m_mode == CreatureMode::TurnAway ? 4 : m_settings->species == Species::Sumo ? SumoSpeed() : m_settings->moveSpeed.At(m_excitement);
  if (wantsToMove && speed > 0) {
    Vector way = m_wayPoint.value_or(*m_aim) - position;
    if (!m_settings->flies)
      way[1] = 0;
    const float distance = Length(way);
    if (distance > 0.05f && GoesAhead()) {
      Vector ahead = Forward();
      if (m_settings->flies) // up and down as the target is
        ahead = ahead * (Length(Flat(way)) / distance) + Vector{0, way[1] / distance, 0};
      walk = walk + ahead * (speed * slowed * kStep);
    } else if (distance > 0.05f && !MustTurnFirst(way)) {
      walk = walk + way * (std::min(speed * slowed * kStep, distance) / distance);
    }
  }
  return walk;
}

bool Creature::IsAtCliff(const SolidWorld& world, const Vector& way) const {
  constexpr float kAhead = 0.3f, kLift = 0.2f;
  // The body of a Hulk is not above its position.
  const Vector from = Middle() + Direction(Flat(way), Forward()) * kAhead + Vector{0, kLift - m_settings->radius, 0};
  return !world.FindHit(from, {0, -(m_settings->cliffDepth + kLift), 0}, 0);
}

bool Creature::MoveOnGround(const SolidWorld& world, const Vector& movement) {
  constexpr float kGap = 0.01f;
  const float radius = m_settings->radius - kGap;
  const Vector start = Middle();
  const float step = std::max(m_settings->stepHeight, 0.05f);
  const auto go = [&](const Vector& from) { return world.Slide(from, movement, radius); };
  Vector end = go(start);
  const float wanted = Length(movement);
  float done = Dot(Flat(end - start), movement) / std::max(wanted, 1e-6f);
  if (done < wanted * 0.7f) { // perhaps it is only a step
    const auto above = world.FindHit(start, {0, step, 0}, radius);
    const Vector lifted = start + Vector{0, step * (above ? above->fraction * 0.99f : 1), 0};
    const Vector other = go(lifted);
    const float further = Dot(Flat(other - lifted), movement) / std::max(wanted, 1e-6f);
    const auto below = world.FindHit(other, {0, -2 * step, 0}, radius);
    if (further > done + wanted * 0.2f && below && below->normal[1] >= 0.5f) {
      end = other;
      done = further;
    }
  }
  position = position + (end - start);
  return done > wanted * 0.3f;
}

// TurnAwayFromObstacle: to the side, where nothing is in the way
void Creature::TurnAway(Context& context) {
  if (!m_settings->Can(CreatureMode::TurnAway))
    return Enter(CreatureMode::Idle, context);
  constexpr float kLook = 2, kGo = 1.4f;
  const Vector ahead = Forward(), right = {std::cos(yaw), 0, -std::sin(yaw)};
  const Vector target = m_aim.value_or(m_home);
  std::optional<Vector> best;
  for (const Vector& way : {right, right * -1, ahead * -1}) {
    const Vector place = position + way * kGo;
    if (!context.world->FindHit(Middle(), way * kLook, m_settings->radius * 0.9f) && (!best || Length(Flat(target - place)) < Length(Flat(target - *best))))
      best = place;
  }
  Enter(best ? CreatureMode::TurnAway : CreatureMode::Idle, context);
  m_aim = best;
}

bool Creature::IsSolid() const {
  if (IsHarmless() || m_isHidden || IsGhost() || m_isLeaping || m_settings->isRooted || IsServant() || IsSeizing() || IsHolding())
    return false;
  const Species species = m_settings->species;
  return species != Species::Rex && species != Species::Sumo && !IsMonster() && !IsYabu() && !IsLastYabu();
}

// HandleCollisionToActor: they lose most of their speed towards each other, and one that is on top of another slides off with a small jump.
void Creature::KeepApart(Creature& one, Creature& other) {
  const Vector way = one.Middle() - other.Middle();
  const float reach = one.m_settings->radius + other.m_settings->radius, distance = Length(way);
  if (distance >= reach)
    return;
  const Vector normal = Direction(way, one.Forward());
  constexpr float kKept = 0.3f, kOnTop = 0.7f, kSlow = 3, kAway = 2;
  for (Creature* const body : {&one, &other}) {
    const float sign = body == &one ? 1.0f : -1.0f, speed = Dot(body->velocity, normal);
    if (speed * sign < 0)
      body->velocity = body->velocity + normal * (speed * kKept - speed);
    // The original stops them where they touch. Here each one gives way by half, with its next step, so that walls still stop it.
    const Vector side = Direction(Flat(normal), one.Forward());
    body->m_carried = body->m_carried + side * (sign * (reach - distance) / 2);
  }
  const bool isAbove = one.position[1] > other.position[1];
  Creature &top = isAbove ? one : other, &low = isAbove ? other : one;
  if (top.position[1] - low.position[1] >= kOnTop && !top.m_settings->flies && Length(top.velocity) <= kSlow) {
    top.velocity = Direction(Flat(top.position - low.position), top.Forward()) * kAway + Vector{0, kAway, 0};
    top.onGround = false;
  }
}

void Creature::Move(Context& context, const Vector& walk) {
  const SolidWorld& world = *context.world;
  if (IsLastYabu() && m_isAwake && !m_isHidden) { // his pillar lifts him, and he falls when it falls
    velocity = {0, velocity[1], 0};
    return Fall(world, 0);
  }
  if (m_settings->isRooted) {
    velocity = {};
    onGround = true;
    return;
  }
  if (IsRolling())
    return RollOn(world);
  if (IsSumoFloating()) { // only his animation moves him
    position = position + walk;
    velocity = {};
    return;
  }
  const float radius = m_settings->radius;
  if (m_mode == CreatureMode::StunnedByFury && !m_isOver && context.prey) { // Vexx holds it in front of him
    constexpr float kAhead = 0.8f;
    const Vector place = context.prey->position + Vector{-std::sin(context.prey->yaw) * kAhead, m_settings->heldHeight, -std::cos(context.prey->yaw) * kAhead};
    position = position + (world.Slide(Middle(), place - position, radius) - Middle());
    yaw = ModAngle(context.prey->yaw + kPi);
    velocity = {};
    onGround = false;
    m_fallTime = 0;
    return;
  }
  constexpr float kFlightFades = 10;
  if (IsFlying()) {
    velocity = Slower(velocity, kFlightFades * kStep);
    Vector movement = walk + velocity * kStep;
    // HandleTooCloseToGround: it keeps away from the ground, and rises for a second.
    m_lift = Toward0(m_lift, kStep);
    movement[1] += m_lift * kStep;
    if (const auto ground = world.FindHit(Middle(), {0, -(m_settings->groundDistance + radius), 0}, 0); ground && velocity[1] <= 0) {
      m_lift = 1;
      movement[1] = std::max(movement[1], 0.0f);
    }
    const Vector wanted = movement;
    if (m_settings->swims)
      movement = StayInWater(world, movement);
    const Vector done = world.Slide(Middle(), movement, radius) - Middle();
    position = position + done;
    if ((IsGhost() || m_settings->swims) && Length(done - wanted) > Length(wanted) * 0.3f)
      m_wasStopped = true;
    onGround = false;
    m_fallTime = 0;
    // HandleObstacle: it looks ahead, and flies to another side before it touches a wall.
    const CreatureSettings& s = *m_settings;
    const bool mayTurnAway = s.obstacleDistance > 0 && !s.swims && s.Can(CreatureMode::TurnAway) && m_mode != CreatureMode::TurnAway && m_mode != CreatureMode::Recover &&
                             !IsStunned() && !(isPaired && m_mode == CreatureMode::Flank);
    if (mayTurnAway && world.FindHit(position + Vector{0, s.obstacleHeight, 0}, Forward() * s.obstacleDistance, s.obstacleRadius > 0 ? s.obstacleRadius : 0.3f))
      TurnAway(context);
    return;
  }

  const Vector side = Flat(walk) + Flat(velocity) * kStep;
  const float wanted = Length(side);
  const bool isInAir = !onGround || velocity[1] > 0;
  const bool walks = onGround && !IsStunned() && m_mode != CreatureMode::Die && Length(walk) > 0.001f;
  // While it jumps at Vexx, it does not look where it goes.
  const bool isCareful = walks && m_mode != CreatureMode::Attack && m_mode != CreatureMode::Return;
  const bool runsAttack = walks && m_mode == CreatureMode::Attack && m_settings->species == Species::Puggle;
  const bool isSumo = m_settings->species == Species::Sumo, isBoss = isSumo || IsMonster() || IsMummy();
  const bool goesOver = m_settings->species == Species::Rex || (isSumo && (m_mode == CreatureMode::Attack || m_mode == CreatureMode::Flinch));
  if (walks && !goesOver && IsAtCliff(world, walk)) {
    if (m_settings->species == Species::HobbleTrod)
      return Enter(CreatureMode::Idle, context);
    if (IsServant())
      return TurnBack(context);
    if (!isBoss && (isCareful || runsAttack)) {
      Calm(2.5f);
      return Enter(CreatureMode::Return, context);
    }
    velocity = {};
  } else if (isInAir) {
    const auto hit = wanted > 0 ? world.FindHit(Middle(), side, radius) : std::nullopt;
    position = position + (world.Slide(Middle(), side, radius) - Middle());
    if (hit && std::fabs(hit->normal[1]) < kWalkable && Dot(velocity, hit->normal) < 0) { // it bounces off a wall
      constexpr float kBounce = 5;
      velocity = Direction(Flat(hit->normal), {}) * std::min(kBounce, Length(Flat(velocity))) + Vector{0, velocity[1], 0};
    }
  } else if (wanted > 0) {
    const bool isFree = MoveOnGround(world, side);
    m_blocked = isFree || !walks ? 0 : m_blocked + kStep;
    constexpr float kPatience = 0.15f;
    const bool mayTurnAway = (m_mode != CreatureMode::Attack || m_settings->species == Species::GooBeast) && m_settings->species != Species::Flopper && m_settings->species != Species::Rex && !isBoss &&
                             !(isPaired && m_mode == CreatureMode::Flank);
    if (m_blocked > kPatience && m_mode != CreatureMode::TurnAway && mayTurnAway)
      TurnAway(context);
  }

  Fall(world, wanted);
}

// CActor::SetCarrier: whatever stands on something that moves goes with it.
Vector Creature::RideGround(const SolidWorld& world) {
  if (!onGround || !m_ground || m_ground->object >= world.Objects().size())
    return {};
  const auto& ground = world.Objects()[m_ground->object];
  if (!ground.isSolid || ground.place == m_ground->place)
    return {};
  const Vector inside = Transform(m_ground->inverse, position), ahead = Transform(m_ground->inverse, position + Vector{std::sin(yaw), 0, std::cos(yaw)});
  const Vector before = position;
  position = Transform(ground.place, inside);
  const Vector way = Transform(ground.place, ahead) - position;
  if (way[0] != 0 || way[2] != 0)
    yaw = std::atan2(way[0], way[2]);
  m_ground->place = ground.place;
  m_ground->inverse = ground.inverse;
  return position - before;
}

// Down, or up. On the ground it follows slopes and small steps. `wanted`: how far it wanted to go to the side
void Creature::Fall(const SolidWorld& world, float wanted) {
  constexpr float kFriction = 1.5f;
  const float radius = m_settings->radius;
  velocity[1] -= kGravity * m_settings->gravity * kStep;
  const bool wasOnGround = onGround && velocity[1] <= 0;
  const float reach = wasOnGround ? std::max(m_settings->stepHeight, 0.1f) + wanted : 0;
  if (velocity[1] > 0) {
    const auto above = world.FindHit(Middle(), {0, velocity[1] * kStep, 0}, radius);
    position[1] += velocity[1] * kStep * (above ? above->fraction * 0.99f : 1);
    if (above)
      velocity[1] = 0;
    onGround = false;
    m_fallTime = 0;
    return;
  }
  // The ball that looks for the ground is smaller, so that a wall beside the creature does not matter, and starts a little higher.
  const float small = radius * 0.6f, lift = radius * 0.5f;
  const Vector from = Middle() + Vector{0, lift - (radius - small), 0};
  const float down = std::max(-velocity[1] * kStep, reach);
  const auto hit = world.FindHit(from, {0, -(lift + down), 0}, small);
  const float drop = hit ? hit->fraction * (lift + down) - lift : down;
  if (hit && hit->normal[1] >= kGround) {
    position[1] -= drop - 0.002f;
    onGround = true;
    groundTypes = hit->types;
    m_ground = {hit->object, world.Objects()[hit->object].place, world.Objects()[hit->object].inverse};
    velocity[1] = 0;
    m_fallTime = 0;
    velocity = Slower(velocity, kGravity * kFriction * kStep);
    return;
  }
  position[1] -= std::min(std::max(drop, 0.0f), -velocity[1] * kStep);
  if (hit) // it slips off a steep place
    position = world.Slide(Middle(), Flat(hit->normal) * (2 * kStep), radius) - (Middle() - position);
  onGround = false;
  m_fallTime += kStep;
}

bool Creature::TouchesWithPart(const Vector& low, const Vector& high) const {
  for (std::size_t i = 0; i < std::min(m_parts.size(), m_settings->parts.size()); ++i)
    if (Distance(position + Turned(m_parts[i]), low, high) <= m_settings->parts[i].radius + kPreyRadius)
      return true;
  return false;
}

// HandleCollisionWithPlayer
void Creature::Touch(Context& context) {
  const Prey* const prey = context.prey;
  if (prey && prey->passes)
    return;
  if (prey && IsRolling())
    return TouchWithBall(context);
  if (IsMummy() && PassesPrey())
    return;
  if (!prey || !prey->isThere || IsHarmless() || m_isHidden || (IsGhost() && !IsDangerousGhost()) || (m_isLeaping && m_settings->species == Species::BoulderDasher))
    return;
  const Vector middle = Middle();
  const Vector low = prey->position + Vector{0, kPreyBottom + kPreyRadius, 0}, high = prey->position + Vector{0, kPreyTop - kPreyRadius, 0};
  if (Distance(middle, low, high) > m_settings->radius + kPreyRadius + 0.02f && !TouchesWithPart(low, high))
    return;
  for (const Prey::Cover& blow : prey->blows)
    if (Distance(middle, blow.from, blow.to) <= m_settings->radius + blow.radius)
      return; // his blow is there: this is no touch
  auto& events = context.events;
  events.push_back({Event::Kind::Touched});
  if (m_settings->species == Species::MiniGooBeast) {
    constexpr float kBorn = 0.1f; // it cannot die before
    if (m_modeTime <= kBorn)
      return;
    health = 0;
    return Enter(CreatureMode::Die, context);
  }
  if (m_settings->species == Species::Rex)
    return TouchDog(context);
  if (m_settings->species == Species::Sumo)
    return TouchSumo(context);
  if (IsMonster())
    return TouchMonster(context);
  if (prey->isStone && !IsYabu() && !IsLastYabu()) { // everything but the bosses dies
    health = 0;
    return Enter(CreatureMode::Die, context);
  }
  // He jumps on its head.
  if (HasHeadToJumpOn() && prey->position[1] + kPreyBottom > middle[1] + m_settings->radius * 0.5f) {
    m_squashedFor = 0.5f; // PlayerBounceOffOfHeadEffect asks only where his feet are, not whether he falls
    events.push_back({Event::Kind::Bounced});
    return;
  }
  const Vector away = Direction(Flat(prey->position - position), Forward());
  // The touch of a Podling or a Hulk does nothing. The Puggle must run at him.
  if (HurtsByTouch(*prey) && prey->isTarget && m_settings->touchDamage > 0 && prey->canBeHurt && m_touchPause <= 0 && !IsStunned()) {
    m_touchPause = std::max(m_settings->touchPause, 0.1f);
    Event hurt{Event::Kind::Hurt};
    hurt.amount = m_settings->touchDamage;
    hurt.isThrown = m_settings->throwsBack != 0 || m_settings->throwsUp != 0;
    hurt.push = away * m_settings->throwsBack + Vector{0, m_settings->throwsUp, 0};
    if (m_settings->species == Species::Flopper) {
      hurt.isThrown = m_mode == CreatureMode::Bump; // straight up
      hurt.push = away * (m_settings->throwsBack * 0.01f) + Vector{0, m_settings->throwsUp * 1.5f, 0};
    }
    if (!prey->isInvincible)
      events.push_back(hurt);
    if (m_isLeaping || m_settings->species == Species::Moddax || m_settings->species == Species::Flopper || m_settings->species == Species::BoulderDasher || isPaired)
      return;
    if (m_settings->swims)
      return SwimOn(context);
    if (!prey->isInvincible) // BounceAndDamage
      velocity = velocity - away * m_settings->recoilsBack + Vector{0, m_settings->recoilsUp, 0};
    if (m_settings->Can(CreatureMode::Taunt))
      return Enter(CreatureMode::Taunt, context);
    if (IsGhost())
      return Enter(CreatureMode::FadeAway, context);
    if (IsBlowing()) {
      Calm(2);
      return Enter(CreatureMode::Idle, context);
    }
    if (m_settings->species == Species::Krunk || m_settings->species == Species::TikTok) {
      Calm(Draw(context.random, m_settings->ignore));
      return Enter(CreatureMode::Recover, context);
    }
    // EnterModeAfterCollisionWithPlayer: out of its attack it goes on with EnterTauntOrNextBestMode, which without a taunt is
    // EnterApproachOrNextBestMode. The Goo Beast has no taunt: it does not give up, it comes again.
    if (m_settings->species == Species::GooBeast)
      return IsInReach(context, 1) ? void() : EnterFirst({CreatureMode::Approach}, context);
    Calm(std::max(Draw(context.random, m_settings->ignore), 2.0f));
    return EnterFirst({CreatureMode::Retreat, CreatureMode::Patrol}, context);
  }
  if (IsGhost() || m_settings->swims) // it flies through him
    return;
  // CommonStunSetup: what is stunned, or held on his claws, is not in his way. Only a Boulder Dasher that stands stunned is.
  if (IsStunned() && !(m_settings->species == Species::BoulderDasher && m_mode == CreatureMode::Stunned))
    return;
  constexpr float kPush = 6;
  Event push{Event::Kind::Pushed};
  push.push = away * kPush;
  events.push_back(push);
}

float Creature::AdvanceClip() {
  constexpr float kSquashTime = 0.5f;
  height = 1 - (1 - m_settings->squashed) * (1 - std::cos(2 * kPi * m_squashedFor / kSquashTime)) / 2; // RenderMatrix
  const float before = m_clipTime;
  m_clipEnded = m_clip == nullptr;
  if (m_clip) {
    m_clipTime += kStep * m_clip->speed * m_clipSpeed;
    if (m_clipTime >= m_clip->length) {
      m_clipEnded = true;
      m_clipTime = m_clip->repeats ? std::fmod(m_clipTime, std::max(m_clip->length, 0.001f)) : m_clip->length;
    }
  }
  return before;
}

void Creature::NoticeDeath(std::vector<Event>& events) {
  if (health <= 0 && !m_hasDied && m_mode == CreatureMode::Die) {
    m_hasDied = true;
    events.push_back({Event::Kind::Died});
  }
}

// m_AllCreaturesAreBrainDead: UpdateMode, the looking for Vexx, and all turning and walking are left out. It still falls, moves on the spot,
// is hit, and hurts him when he touches it. What it was doing never ends, so one that dies stays where it is.
void Creature::Rest(const SolidWorld& world, const Prey* prey, Random& random, std::vector<Event>& events) {
  if (m_isGone)
    return;
  Context context{&world, prey, random, events};
  if ((IsMummy() || m_settings->species == Species::BlastBug) && m_mode != CreatureMode::Idle && m_mode != CreatureMode::Die)
    Enter(CreatureMode::Idle, context);
  if (IsMummy())
    return NoticeDeath(events);
  m_touchPause = Toward0(m_touchPause, kStep);
  m_squashedFor = Toward0(m_squashedFor, kStep);
  AdvanceClip();
  m_carried = {};
  Move(context, {});
  Touch(context);
  NoticeDeath(events);
}

void Creature::Step(const SolidWorld& world, const Prey* prey, Random& random, std::vector<Event>& events) {
  if (m_isGone)
    return;
  Context context{&world, prey, random, events};
  m_modeTime += kStep;
  m_ignoring = Toward0(m_ignoring, kStep);
  m_touchPause = Toward0(m_touchPause, kStep);
  m_squashedFor = Toward0(m_squashedFor, kStep);
  m_excitement = Toward0(m_excitement, kStep / m_settings->excitedFor);
  if (Sees(prey) && !IsStunned())
    m_excitement = 1;
  if (StaysCalm())
    m_excitement = 0;
  const float before = AdvanceClip();
  const bool walksBack = m_settings->species == Species::HobbleTrod && m_mode == CreatureMode::Evade;
  if (isPaired && m_mode == CreatureMode::Flank) { // the lightning becomes longer
    constexpr float kAside = 4;
    m_carried = m_carried + Direction(Flat(position - partner), Forward()) * (kAside * kStep);
  }
  if (m_flight && m_flight->length > 0) {
    const float part = m_flightTime / m_flight->length;
    m_flightTime = std::fmod(m_flightTime + kStep, m_flight->length);
    const float next = m_flightTime / m_flight->length;
    m_carried = m_carried + Turned(At(m_flight->way, next) - At(m_flight->way, part) + (next < part ? At(m_flight->way, 1) - At(m_flight->way, 0) : Vector{}));
  }
  FollowWay();
  const Vector walk = Walk(before) * (walksBack ? -1.0f : 1.0f) + std::exchange(m_carried, {});
  m_isOver = m_left < 0 ? m_clipEnded : m_modeTime >= m_left;
  Turn();
  if (m_settings->swims)
    PitchToAim();
  Move(context, walk);
  Advance(context);
  Touch(context);

  if (m_settings->staysHome && m_mode == CreatureMode::Idle && !m_aim && Length(Flat(m_home - position)) < kArrived) { // it looks where it looked first
    const float most = m_settings->turnSpeed.usual * kRadians * kStep;
    yaw = ModAngle(yaw + std::clamp(ModAngle(m_homeYaw - yaw), -most, most));
  }
  UpdateOutside(context);
  NoticeDeath(events);
}

// BounceVictimBack
// CCreature::HandleDamage, by something that is not Vexx: what protects it from his blows does not count.
void Creature::Burn(float damage, Random& random, std::vector<Event>& events) {
  if (IsHarmless() || m_isHidden || (IsGhost() && !IsDangerousGhost()) || m_settings->species == Species::Rex)
    return;
  health -= damage;
  events.push_back({Event::Kind::Burnt, CreatureMode::None, CreatureMode::None, AttackKind::None, damage});
  Context context{nullptr, nullptr, random, events};
  if (health <= 0)
    Enter(CreatureMode::Die, context);
}

// HandlePlayerAttack
void Creature::Take(const Blow& blow, const Prey& prey, Random& random, std::vector<Event>& events) {
  if (IsHarmless() || (m_isHidden && !IsLastYabu()) || (IsGhost() && !IsDangerousGhost()) || blow.number == m_lastBlow || blow.kind == AttackKind::None)
    return;
  if (IsLastYabu()) { // only his own fire hurts him
    Context context{nullptr, &prey, random, events};
    StrikeBall(blow, prey, context);
    return;
  }
  const Vector middle = Middle();
  bool isHit = Distance(middle, blow.from, blow.to) <= blow.radius + m_settings->radius;
  for (std::size_t i = 0; m_settings->species != Species::Moddax && !isHit && i < std::min(m_parts.size(), m_settings->parts.size()); ++i)
    isHit = Distance(position + Turned(m_parts[i]), blow.from, blow.to) <= blow.radius + m_settings->parts[i].radius;
  if (!isHit)
    return;
  if (IsMonster()) {
    Context context{nullptr, &prey, random, events};
    return TakeAsMonster(blow, context);
  }
  m_lastBlow = blow.number;
  if (m_settings->species == Species::Rex) { // nothing hurts him, but he feels it on his head
    events.push_back({Event::Kind::Hit, CreatureMode::None, CreatureMode::None, blow.kind, 0});
    if (!m_parts.empty() && Distance(position + Turned(m_parts[0]), blow.from, blow.to) <= blow.radius + m_settings->parts[0].radius) {
      Context context{nullptr, &prey, random, events};
      Enter(CreatureMode::Stunned, context);
    }
    return;
  }
  if (IsMummy()) {
    Context context{nullptr, &prey, random, events};
    return TakeAsMummy(blow, context);
  }
  if (IsYabu()) // nothing hurts him
    return events.push_back({Event::Kind::Hit, CreatureMode::None, CreatureMode::None, blow.kind, 0});
  if (m_settings->species == Species::Sumo) {
    Context context{nullptr, &prey, random, events};
    return TakeAsSumo(blow, prey, context);
  }
  const auto kind = static_cast<std::size_t>(blow.kind);
  const bool isGuarding = IsGuarding() || HasShell(blow.kind, prey);
  // Every blow counts: CCreature::Setup sets the time of safety after a hit (`hstime`) to 0, whatever the file of the creature says.
  const float damage = isGuarding ? 0 : blow.damage * m_settings->damage[kind];
  using enum AttackKind;
  if (m_servant.isWeak && (blow.kind == Slash1 || blow.kind == Slash2 || blow.kind == Slash3 || blow.kind == Uppercut || blow.kind == Slam))
    health = std::min(health, 1.0f);
  const bool wasAlive = health > 0;
  health -= damage;
  if (m_settings->species == Species::GooBeast && wasAlive && health <= 0)
    events.push_back({Event::Kind::Splits});
  m_excitement = 1;
  m_ignoring = 0;
  events.push_back({Event::Kind::Hit, CreatureMode::None, CreatureMode::None, blow.kind, damage});
  if (isGuarding) {
    const bool isResting = m_mode == CreatureMode::Idle || m_mode == CreatureMode::Patrol || m_mode == CreatureMode::Return;
    if (m_settings->species == Species::BoulderDasher && isResting) { // that wakes it up
      Context context{nullptr, &prey, random, events};
      Enter(CreatureMode::Approach, context);
    }
    if (m_settings->species == Species::TikTok) {
      Context context{nullptr, &prey, random, events};
      WakeTikTok(context);
    }
    // HandleBeingHurt comes after every blow of Vexx, also after one that did nothing. Most of those that can guard replace it; the
    // BlastBug does not, so a blow on its shell stuns and pushes it all the same.
    if (m_settings->species != Species::BlastBug)
      return;
  }
  const bool isHeld = prey.isStabbing && blow.kind == Slash1, isLight = blow.kind == Slash1 || blow.kind == Slash2;
  const bool wasInAir = m_mode == CreatureMode::StunnedFar || m_mode == CreatureMode::StunnedHigh;
  if (wasInAir)
    ++m_stunCount;
  if (wasInAir && isLight && m_settings->Can(CreatureMode::Stunned)) // SetMode(0) forgets the count, though the mode stays
    m_stunCount = 0;
  CreatureMode next = CreatureMode::Stunned;
  if (blow.kind == Uppercut || blow.kind == Kick || blow.kind == Slam)
    next = CreatureMode::StunnedHigh;
  else if (blow.kind == Slash3 || blow.kind == Elbow || blow.kind == Pound || (wasInAir && !isHeld))
    next = CreatureMode::StunnedFar;
  // CPlayerAttack::BounceVictimBack. What rises gets a little faster with each blow.
  const Vector way = PushWay(blow, prey);
  const Vector up = {0, blow.up * m_settings->up[kind], 0};
  const auto rise = [&] {
    velocity = Vector{-std::sin(prey.yaw), 0, -std::cos(prey.yaw)} * std::min(static_cast<float>(m_stunCount + 1) * 0.5f, 3.0f) + up; // where he looks
    onGround = false;
  };
  if (m_mode == CreatureMode::StunnedHigh && !isHeld && (next == CreatureMode::StunnedHigh || !m_settings->Can(next))) { // he keeps it in the air
    m_modeTime = 0;
    return rise();
  }
  velocity = way * (blow.back * m_settings->back[kind]) + up;
  yaw = std::atan2(way[0], way[2]); // it looks at who hit it

  Context context{nullptr, &prey, random, events};
  if (m_settings->species == Species::BoulderDasher) // its HandleBeingHurt is empty: a blow does not stun it, nor stun it anew
    return health <= 0 ? Enter(CreatureMode::Die, context) : void();
  if (m_settings->Can(next) && next != CreatureMode::Stunned) {
    if (velocity[1] > 0)
      onGround = false;
    Enter(next, context);
    if (next == CreatureMode::StunnedHigh)
      rise();
    return;
  }
  if (isHeld && m_settings->Can(CreatureMode::Stunned)) // IgnoreDeath: it dies after the last stab
    return Enter(CreatureMode::StunnedByFury, context);
  if (health <= 0)
    return Enter(CreatureMode::Die, context);
  if (m_settings->species == Species::Sliph)
    return Enter(CreatureMode::GoIn, context);
  if (m_settings->swims || IsServant()) // nothing stops it
    return;
  EnterFirst({CreatureMode::Stunned, CreatureMode::Recover}, context);
}

} // namespace vexxed
