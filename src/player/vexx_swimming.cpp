// Vexx in the water. It follows EnterWater, ExitWater, WaterSurfaceIdleAdvance, WaterSurfaceSwimAdvance, UnderwaterIdleAdvance,
// UnderwaterSwimAdvance and the functions named below, all in PlayerObject.cpp of Vexx Decompiled.
// See docs/notes/swimming.md.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

namespace {

constexpr float kFloatDepth = 0.25f;           // of his middle, at the surface
constexpr float kDivePitch = -80 * kRadians;
constexpr float kLeastPress = 0.05f;           // of the swim button, which knows how far it is pressed

// FloatCosBlend: quick at first
float Blend(float from, float to, float time, float duration) {
  const float part = std::sqrt(std::clamp(time / duration, 0.0f, 1.0f));
  return from + (to - from) * (1 - std::cos(part * kPi)) / 2;
}

// How high the surface of the water is, if there is one at most this far above or below.
std::optional<float> FindSurface(const SolidWorld& world, const Vector& place, float range) {
  const auto isWater = [&](float height) { return world.FindWater({place[0], height, place[2]}) != nullptr; };
  const bool isIn = isWater(place[1]);
  float low = isIn ? place[1] : place[1] - range, high = low + range;
  if (isWater(high) || (!isIn && !isWater(low)))
    return std::nullopt;
  constexpr float kExact = 0.001f; // the original stops at 0.01, but then he trembles
  while (high - low > kExact) {
    const float middle = (low + high) / 2;
    (isWater(middle) ? low : high) = middle;
  }
  return low;
}

} // namespace

// Where he looks, also up or down
Vector Vexx::Ahead() const { return Turned({0, std::sin(lean), -std::cos(lean)}, yaw); }

// HeadOutOfTheWater, the other way around
bool Vexx::IsHeadInWater(const SolidWorld& world) const {
  constexpr float kTop = 0.35f;
  return world.FindWater(position + Turned({0, std::cos(lean) * kTop, std::sin(lean) * kTop}, yaw)) != nullptr;
}

// `wasWalking`: he comes from the shore, and not from above.
void Vexx::EnterWater(const SolidWorld& world, bool wasWalking) {
  if (IsStone()) // he sinks, and walks on the ground below
    return;
  if (power == Power::Glide)
    power = Power::None;
  const bool dives = action == Action::Dive;
  Change(Action::WaterIdle); // from here on, his head counts as that of a swimmer
  lean = bank = bob = 0;
  if (dives) // UnderwaterIdleAdvance: out of the swan dive he goes on steeply down
    lean = kDivePitch;
  if (wasWalking && !IsHeadInWater(world))
    Change(Action::SurfaceIdle);
  onGround = m_isStuck = false;
  m_swimForce = m_lastSwimForce = m_turnLeft = 0;
  m_strokes = {};
  m_fallTime = 0;
  m_airTime = 0;
  m_airHits = 0;
  m_airStands = false; // UpdateDrowningTimersAndApplyAnyDamage: each dive starts the clock again, also one that a link had stopped
  m_mayKick = m_mayBlast = true;
}

// UpdateBasicPhysics in actor_collision_response.cpp, and CRegion::ApplyTo: he is as heavy as the water, so nothing pulls
// him down. The faster he is, the more the water slows him down.
void Vexx::MoveInWater(const VexxSettings& settings, const SolidWorld& world, const Vector& force) {
  const Water* const water = world.FindWater(position);
  const float slower = water ? settings.waterArea * water->drag * 10 * Length(velocity) / settings.mass * kStep : 0;
  velocity = velocity * (1 - std::min(slower, 1.0f)) + force * (kStep / settings.mass);
  FollowPush(settings, world);
  MoveInAir(world, Way());
}

// GoFromSwimmingToStanding in player_swim_drift.cpp: where the ground is so high that he can stand out of the water.
bool Vexx::StandUpInWater(const SolidWorld& world) {
  constexpr float kDown = 0.27f;
  const auto floor = world.FindHit(position, {0, -kDown, 0}, kRadius);
  if (!floor)
    return false;
  const Vector place = position + Vector{0, -kDown * floor->fraction - kFeet, 0};
  if (world.FindWater(place))
    return false;
  position = place;
  Change(Action::Idle);
  onGround = true;
  m_ground = floor->normal[1] >= kWalkable ? floor->normal : Vector{0, 1, 0};
  m_isSlippery = false;
  m_friction = floor->friction;
  groundTypes = floor->types;
  velocity[1] = 0;
  return true;
}

// AddSwing and UpdateSwimStroke: each press is a stroke. It gets strong quickly, and then weaker for a long time.
void Vexx::UpdateStrokes(const VexxSettings& settings, float swim, bool isPressed) {
  constexpr float kPause = 0.6f, kRise = 0.3f, kHold = 0.25f, kFall = 2.5f, kFallReleased = 1.5f, kSoft = 0.4f;
  m_sinceStroke += kStep;
  if (isPressed && m_sinceStroke > kPause) {
    const auto free = std::find_if(m_strokes.begin(), m_strokes.end(), [](const Stroke& stroke) { return !stroke.isUsed; });
    if (free != m_strokes.end()) {
      *free = {true, 0, 0};
      m_sinceStroke = 0;
      if (action == Action::SurfaceIdle)
        Change(Action::SurfaceSwim);
    }
  }
  m_swimForce = 0;
  for (Stroke& stroke : m_strokes) {
    if (!stroke.isUsed)
      continue;
    stroke.time += kStep;
    const float fallTime = swim > kLeastPress ? kFall : kFallReleased;
    const float falling = stroke.time - kRise - kHold;
    if (stroke.time <= kRise) {
      const float part = swim > kSoft ? (swim - kSoft) / (1 - kSoft) : 0;
      stroke.peak = std::max(stroke.peak, settings.surfaceForce * (swim > kSoft ? part * part : swim));
      m_swimForce += Blend(0, stroke.peak, stroke.time, kRise);
    } else if (falling <= 0) {
      m_swimForce += stroke.peak;
    } else {
      m_swimForce += Blend(stroke.peak, 0, falling, fallTime);
      stroke.isUsed = falling < fallTime;
    }
  }
}

void Vexx::SwimAtSurface(const VexxSettings& settings, const SolidWorld& world, float swim, bool isPressed) {
  constexpr float kBobSpeed = 144 * kRadians, kBobHeight = 0.08f; // AdvanceSwimBob
  constexpr float kRange = 1, kLevel = 0.6f; // the last one: he straightens up a little more slowly than in the original
  lean *= kLevel;
  bank *= kLevel;
  // m_yawStep: he finishes the turn also when the stick is let go.
  if (m_isPushed)
    m_turnLeft = ModAngle(m_wantedYaw - yaw);
  const float most = settings.surfaceTurnSpeed * kRadians * kStep, turn = std::clamp(m_turnLeft, -most, most);
  yaw = ModAngle(yaw + turn);
  m_turnLeft -= turn;
  UpdateStrokes(settings, swim, isPressed);
  velocity[1] = 0;
  const Vector start = position;
  MoveInWater(settings, world, Forward() * m_swimForce);
  if (m_wall && LeapToShore(settings, world, *m_wall))
    return;
  if (StandUpInWater(world))
    return;
  if (IsHeadInWater(world))
    return Change(Action::WaterIdle);
  // EnsureMinimumDistanceBelowWaterSurface in player_carry_walk.cpp: not while he touches the shore, so that he can get
  // higher there.
  constexpr float kFree = 0.0001f;
  if (Length(position - start - Way()) < kFree && !m_wall) {
    if (const auto surface = FindSurface(world, position, kRange)) {
      const Vector way = {0, *surface - kFloatDepth - position[1], 0};
      if (!FindBodyHit(world, position, way))
        position = position + way;
    }
  }
  m_bobAngle = ModAngle(m_bobAngle + kBobSpeed * kStep);
  bob = std::sin(m_bobAngle) * kBobHeight;
  if (action == Action::SurfaceSwim && m_swimForce == 0)
    Change(Action::SurfaceIdle);
}

// DiveFromWaterSurface in player_carry_weight.cpp
void Vexx::DiveFromSurface(const VexxSettings& settings) {
  constexpr float kSpeed = 5;
  Change(Action::WaterSwim);
  lean = kDivePitch;
  velocity = Ahead() * (kSpeed + settings.waterForce / settings.mass * kStep);
  m_swimForce = m_lastSwimForce = settings.waterForce;
}

void Vexx::Drift(const VexxSettings& settings, const SolidWorld& world) {
  MoveInWater(settings, world, {});
  UseAir();
}

// The button moves him forward. The stick turns him: to the sides, and like in an airplane, forward is down.
void Vexx::SwimUnderWater(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kSteepest = 80 * kRadians, kLevel = 0.1f, kBankBlend = 0.03f, kSurfaceTime = 0.5f;
  const bool hasPower = power == Power::Swim;
  const float most = hasPower ? settings.suitForce : settings.waterForce;
  const float slowTurn = hasPower ? settings.suitTurnSpeed : settings.waterTurnSpeed;
  const float fastTurn = hasPower ? settings.mostSuitTurnSpeed : settings.mostWaterTurnSpeed;
  const float slowPitch = hasPower ? settings.suitPitchBlend : settings.pitchBlend;
  const float fastPitch = hasPower ? settings.mostSuitPitchBlend : settings.mostPitchBlend;
  const float share = m_swimForce / most;
  const float target = -std::clamp(controls.forward, -1.0f, 1.0f) * kSteepest;
  lean += ModAngle(target - lean) * (slowPitch + (fastPitch - slowPitch) * share);
  m_turnLeft = 0;
  // In the step in which he begins to swim, or goes on in another direction, he only drifts.
  const Action way = target < -kLevel ? Action::WaterSwimDown : target > kLevel ? Action::WaterSwimUp : Action::WaterSwim;
  if (action != Action::WaterIdle && action != way) {
    Change(way);
    return Drift(settings, world);
  }
  // SwimmingTurnRate and Bank
  const float turn = -controls.right * (slowTurn + (fastTurn - slowTurn) * share);
  yaw = ModAngle(yaw + turn * kRadians * kStep);
  const float lying = turn == 0 || Length(velocity) == 0 ? 0 : std::copysign(settings.waterBank * kRadians, turn);
  bank += (lying - bank) * kBankBlend;

  // UpdateSwimForce in player_swim_input.cpp
  const float pressed = std::max(controls.swim - kLeastPress, 0.0f) / (1 - kLeastPress);
  const float wanted = std::min(pressed * pressed * 2, 1.0f) * most;
  const float before = m_swimForce;
  m_swimForce = wanted > before ? m_lastSwimForce + (wanted - m_lastSwimForce) / 2 : wanted;
  m_lastSwimForce = before;

  const bool swam = action != Action::WaterIdle, surfaces = swam || m_actionTime > kSurfaceTime;
  if (!swam && m_swimForce != 0 && (!surfaces || IsHeadInWater(world))) {
    Change(Action::WaterSwim);
    return Drift(settings, world);
  }
  if (swam && m_swimForce == 0)
    Change(Action::WaterIdle);
  MoveInWater(settings, world, Ahead() * m_swimForce);
  if (surfaces && !IsHeadInWater(world))
    return hasPower && swam ? StartBurstLeap(settings) : Change(Action::SurfaceIdle);
  if (!StandUpInWater(world))
    UseAir();
}

// player_cliff_climb_up.cpp and player_portal_check.cpp: the first time, his air lasts for 32 seconds. After each hit he
// has half of the time until the next one.
void Vexx::UseAir() {
  if (power == Power::Swim) {
    m_airTime = 0;
    return;
  }
  m_airTime += m_airStands ? 0 : kStep;
  if (m_airTime < AirTime())
    return;
  m_airTime = m_airWhole = 0;
  ++m_airHits;
  // HandleDamage, kind 4: the clock starts again, but a link's protection keeps the hit away, as does the time in which he is no
  // target. The moment after another hit does not: the clock ends it.
  if (isInvincible || m_isProtected || m_isGuarded || !m_isTarget)
    return;
  m_taken = Taken{HarmKind::Drowned, --health};
  if (health <= 0)
    Change(Action::Drown);
}

void Vexx::ChangeAir(int change, float seconds) {
  const float left = AirTime() - m_airTime;
  float next = left;
  switch (change) {
  case 0: next = seconds; break;
  case 1: next = 0; break;
  case 2: next = left + seconds; break;
  case 3: next = std::max(left - seconds, 0.0001f); break;
  case 4: next = std::max(left, seconds); break;
  case 5: next = std::min(left, seconds); break;
  case 6: m_airStands = IsUnderWater(); return; // PauseDrowningTimer: until the next dive
  case 7: m_airStands = false; return;
  default: return;
  }
  if (!IsUnderWater()) // SetDrowningTimer
    return;
  constexpr float kUsual = 32;
  next = next <= 0 ? kUsual : next;
  m_airWhole = std::max(AirTime(), next);
  m_airTime = m_airWhole - next;
}

float Vexx::AirTime() const {
  constexpr float kAirTime = 32, kShortest = 1;
  constexpr int kMostHits = 5; // after them it does not get shorter
  if (m_airWhole > 0)
    return m_airWhole;
  return std::max(kAirTime / static_cast<float>(1 << std::min(m_airHits, kMostHits)), kShortest);
}

std::optional<std::array<float, 2>> Vexx::AirLeft() const {
  if (!IsUnderWater() || power == Power::Swim)
    return std::nullopt;
  return std::array{AirTime() - m_airTime, AirTime()};
}

// CheckForLeapingFromWaterToShore in player_swim_paddle.cpp: if he swims against something steep
bool Vexx::LeapToShore(const VexxSettings& settings, const SolidWorld& world, const Hit& hit) {
  constexpr float kLowest = -0.7f, kHighest = 0.5f, kRoom = 2;
  if ((hit.kinds & CollisionMesh::Face::kNoWallGrab) != 0 || hit.surface[1] < kLowest || hit.surface[1] > kHighest ||
      -Dot(Forward(), hit.surface) < std::sin(settings.shoreLeapAngle * kRadians) || world.FindHit(position, {0, kRoom, 0}, kRadius))
    return false;
  Change(Action::LeapToShore);
  m_actionTime = -kStep; // the next step is the first one of the animation, and goes the farthest
  return true;
}

// WaterLeapToShoreAdvance: his animation carries him. After it he still moves forward for a moment.
void Vexx::AdvanceLeapToShore(const VexxSettings& settings, const SolidWorld& world) {
  const float time = ClipTime(settings, Clip::LeapToShore), end = ClipEnd(settings, Clip::LeapToShore);
  const auto place = [&](const std::vector<float>& way, float at) { return At(way, std::min(at, end) / time) * CarriedPart(settings, at); };
  const auto step = [&](const std::vector<float>& way) { return (place(way, m_actionTime + kStep) - place(way, m_actionTime)) / kStep; };
  lean = bank = 0;
  // He keeps the speed that he has, and the animation comes on top of it.
  m_drift = (Forward() * step(settings.swim.leapForward) + Vector{0, step(settings.swim.leapUp), 0}) * kStep;
  MoveInWater(settings, world, {});
  constexpr float kKickTime = 0.6f, kLatestPress = 0.3f; // AttemptToHandleActionButtonPress
  if (m_actionTime > kKickTime && m_sinceAttackPressed <= kLatestPress && !onGround) {
    m_sinceAttackPressed = 1000;
    m_mayKick = false;
    return StartInAir(Action::FlareKick, settings.kickSpeed);
  }
  if (m_actionTime < ClipEnd(settings, Clip::LeapToShore))
    return;
  // SetVelocityOverride: for a moment something pushes him forward.
  m_push = Forward() * settings.shoreLeapSpeed;
  m_pushTime = settings.shoreLeapTime;
  m_pushSlows = settings.shoreLeapSpeed / settings.shoreLeapTime;
  Change(onGround ? Action::Idle : Action::Fall);
  m_ranOffEdge = false;
}

void Vexx::Swim(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kLatestJump = 0.3f, kJumpRange = 2, kBelow = 1;
  const bool pressesSwim = controls.swim > kLeastPress && !m_swimHeld;
  m_swimHeld = controls.swim > kLeastPress;
  m_wall.reset();
  bob = 0;
  if (action == Action::LeapToShore)
    return AdvanceLeapToShore(settings, world);
  if (action == Action::Drown) {
    EndLife(ClipEnd(settings, Clip::Drown));
    // CPlayerObject::HandleDeath (DEATH_UNDERWATER_FROZEN): density 0.95 gently floats him toward the surface
    const Vector buoyancy = m_isFrozenDeath ? Vector{0, 0.05f * kGravity * settings.mass, 0} : Vector{};
    if (!m_isFrozenDeath) { // HandleDeath and DeathAdvance, mode 119: level, and down at 0.75 m/s
      constexpr float kSinking = 0.75f;
      lean = 0;
      velocity[1] = -kSinking;
    }
    return MoveInWater(settings, world, buoyancy);
  }
  if (IsAtSurface()) {
    m_airTime = 0;
    m_airHits = 0;
    m_airStands = false;
    if (m_sinceJumpPressed <= kLatestJump) { // AttemptToHandleJumpButtonPress in player_ground_pound.cpp
      if (const auto surface = FindSurface(world, position, kJumpRange); surface && !FindBodyHit(world, position, {0, *surface - position[1], 0}))
        position[1] = *surface;
      bank = 0;
      StartJump(settings, Action::Jump);
      ControlInAir(settings);
      return MoveInWater(settings, world, {}); // it still slows him down in this step, so he does not get as high as from the ground
    }
    if (m_sinceCrouchPressed == 0)
      DiveFromSurface(settings);
  }
  if (IsAtSurface())
    SwimAtSurface(settings, world, controls.swim, pressesSwim);
  else
    SwimUnderWater(settings, world, controls);
  // ExitWater
  if (!IsSwimming() || action == Action::LeapToShore || world.FindWater(position))
    return;
  if (power == Power::Swim)
    return StartBurstLeap(settings);
  if (world.FindWater(position - Vector{0, kBelow, 0}))
    return Change(Action::SurfaceIdle);
  bank = 0;
  Change(Action::Fall);
  m_ranOffEdge = false;
}

} // namespace vexxed
