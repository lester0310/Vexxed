#include "vexx.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;
using Action = Vexx::Action;

constexpr float kPi = 3.14159265f;
constexpr float kRadians = kPi / 180;
constexpr float kWorldGravity = 9.8f;
constexpr float kWalkable = 0.70710678f; // height of the direction of a slope of 45 degrees
constexpr float kRadius = 0.3f;          // of the three balls that are his body
constexpr float kFeet = -0.32f, kMiddle = -0.02f, kHead = 0.26f;
constexpr float kStepHeight = 0.36f;     // how far he can step up or down
constexpr float kGap = 0.005f;           // stays between him and what he touches

float ModAngle(float angle) { return std::remainder(angle, 2 * kPi); }
Vector ForwardOf(float yaw) { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
float YawOf(const Vector& direction) { return std::atan2(-direction[0], -direction[2]); }
float Approach(float value, float wanted, float step) {
  return value < wanted ? std::min(value + step, wanted) : std::max(value - step, wanted);
}
// Leaves out what goes into the surface.
Vector Along(const Vector& movement, const Vector& normal) { return movement - normal * std::min(Dot(movement, normal), 0.0f); }
bool IsSlippery(const Hit& hit) { return (hit.face->Kinds() & CollisionMesh::Face::kSlippery) != 0; }

} // namespace

Vector Vexx::Forward() const { return ForwardOf(yaw); }
float Vexx::HorizontalSpeed() const { return std::hypot(velocity[0], velocity[2]); }
bool Vexx::StandsOnSlide() const { return m_isSlippery && m_ground[1] < std::cos(5 * kRadians); }

void Vexx::Change(Action next) {
  action = next;
  m_actionTime = 0;
  m_landedSoftly = false;
}

// ----- Moving through the level -----

std::optional<Vexx::BodyHit> Vexx::FindBodyHit(const SolidWorld& world, const Vector& from, const Vector& movement) const {
  std::optional<BodyHit> best;
  for (const float height : {kFeet, kMiddle, kHead}) {
    const auto hit = world.FindHit(from + Vector{0, height, 0}, movement, kRadius);
    if (hit && (!best || hit->fraction < best->fraction))
      best = BodyHit{*hit, height == kFeet};
  }
  return best;
}

// Goes to where he touches something, and leaves a small gap. Without it, he would get caught on what he only
// passes along.
void Vexx::GoTo(const SolidWorld& world, const Hit& hit, const Vector& movement) {
  position = position + movement * hit.fraction;
  const Vector away = hit.normal * kGap;
  if (!FindBodyHit(world, position, away))
    position = position + away;
}

// MoveWithStepping: goes up a step if there is something to stand on behind it.
bool Vexx::StepUp(const SolidWorld& world, const Vector& movement) {
  const Vector flat = {movement[0], 0, movement[2]};
  const float distance = Length(flat);
  if (distance <= 0)
    return false;
  const Vector direction = flat * (1 / distance);
  const auto above = FindBodyHit(world, position, {0, kStepHeight, 0});
  const float raise = kStepHeight * (above ? above->fraction * 0.98f : 1);
  const Vector start = position + Vector{0, raise, 0};
  // A small movement would only reach the edge of the step, so this looks farther.
  const float stride = std::max(distance, kStepHeight);
  const auto ahead = FindBodyHit(world, start, direction * stride);
  const float free = ahead ? ahead->fraction * stride - kGap : stride;
  if (free < distance)
    return false;
  const Vector down = {0, -(raise + kStepHeight), 0};
  const auto landing = FindBodyHit(world, start + direction * free, down);
  if (!landing || !landing->isFoot || landing->normal[1] < kWalkable)
    return false;
  const Vector end = start + direction * distance;
  const auto floor = FindBodyHit(world, end, down);
  if (!floor || !floor->isFoot)
    return false;
  position = end + Vector{0, std::min(down[1] * floor->fraction + kGap, 0.0f), 0};
  onGround = true;
  m_ground = landing->normal;
  m_isSlippery = IsSlippery(*landing);
  m_edge = {};
  return true;
}

// CheckForGroundJustBelowFeet: at the foot of something steep, he touches that first. The ground is a little
// farther down along it. This finds it in the same way as landing does, so that both always agree.
bool Vexx::SettleBesideWall(const SolidWorld& world) {
  constexpr float kNearby = 0.2f;
  const Vector place = position, speed = velocity;
  velocity = {0, -1, 0};
  MoveInAir(world, {0, -kNearby, 0});
  velocity = speed;
  if (!onGround)
    position = place;
  return onGround;
}

// Finds the ground below his feet, and puts him on it.
void Vexx::Settle(const SolidWorld& world) {
  constexpr float kLowestEdge = 0.2f; // where he loses his hold on the edge of a surface
  const auto floor = FindBodyHit(world, position, {0, -kStepHeight, 0});
  if (!floor)
    return;
  const float height = floor->normal[1];
  if ((!floor->isFoot || height < kWalkable) && SettleBesideWall(world))
    return;
  if (!floor->isFoot)
    return;
  const bool isSlippery = IsSlippery(*floor);
  const bool isEdge = Dot(floor->normal, floor->surface) < 0.999f;
  if (height < kWalkable && !m_isStuck && !(height > kLowestEdge && (isSlippery || (isEdge && floor->surface[1] >= kWalkable))))
    return;
  position[1] -= std::max(kStepHeight * floor->fraction - kGap, 0.0f);
  onGround = true;
  m_isSlippery = isSlippery;
  m_edge = isEdge ? Vector{floor->normal[0], 0, floor->normal[2]} : Vector{};
  // On an edge, he moves as on the surface that ends there.
  m_ground = isEdge && floor->surface[1] >= kWalkable ? floor->surface : floor->normal;
}

void Vexx::MoveOnGround(const SolidWorld& world, Vector movement) {
  constexpr int kMostTries = 3;
  onGround = false;
  const Vector start = position;
  const float wanted = Length(movement);
  bool isBlocked = false;
  for (int i = 0; i < kMostTries; ++i) {
    const float length = Length(movement);
    if (length < 0.00001f)
      break;
    const auto hit = FindBodyHit(world, position, movement);
    if (!hit) {
      position = position + movement;
      break;
    }
    if (StepUp(world, movement))
      return;
    GoTo(world, *hit, movement);
    // CalculateRedirectedStepParallelToWall: he stays on the ground, and goes along the wall.
    isBlocked = true;
    const Vector side = {hit->normal[0], 0, hit->normal[2]};
    if (Length(side) < 0.001f)
      break;
    movement = Along(movement * (1 - hit->fraction), Direction(side, {}));
  }
  // A wall takes his speed only if it is straight ahead.
  constexpr float kStopped = 0.2f;
  if (isBlocked && Length(position - start) < wanted * kStopped)
    velocity = {};
  Settle(world);
  // In a corner that is narrower than he is, the walls can keep him from touching the ground again.
  constexpr float kStayed = 0.01f;
  if (!onGround && Length(m_edge) == 0 && Length(position - start) < kStayed) {
    position = start;
    onGround = true;
  }
}

// MoveWithoutStepping
void Vexx::MoveInAir(const SolidWorld& world, Vector movement) {
  constexpr int kMostHits = 5;
  onGround = false;
  Vector last{};
  for (int i = 0; i < kMostHits; ++i) {
    const float length = Length(movement);
    if (length < 0.00001f)
      return;
    const auto hit = FindBodyHit(world, position, movement);
    if (!hit) {
      position = position + movement;
      return;
    }
    GoTo(world, *hit, movement);
    const bool isSlippery = IsSlippery(*hit);
    if (hit->isFoot && velocity[1] <= 0 && (hit->normal[1] >= kWalkable || (isSlippery && hit->normal[1] > 0.2f))) {
      onGround = true;
      m_ground = hit->normal;
      m_isSlippery = isSlippery;
      m_edge = {};
      return;
    }
    movement = Along(movement * (1 - hit->fraction), hit->normal);
    velocity = Along(velocity, hit->normal);
    // Between two walls there is only one way: along both.
    if (i > 0 && Dot(movement, last) < 0) {
      const Vector along = Direction(Cross(hit->normal, last), {});
      movement = along * Dot(movement, along);
      velocity = along * Dot(velocity, along);
    }
    last = hit->normal;
  }
}

// ----- What the player wants -----

void Vexx::ReadStick(const VexxSettings& settings, const VexxControls& controls, float cameraYaw) {
  constexpr float kRest = 0.3f, kSlowest = 0.5f, kFull = 0.95f;
  m_strength = std::min(std::hypot(controls.right, controls.forward), 1.0f);
  m_isPushed = m_strength >= kRest;
  if (!m_isPushed)
    m_strength = 0;
  else
    m_wantedYaw = cameraYaw + std::atan2(-controls.right, controls.forward);
  // CalculateDesiredHorizontalVelocityScale
  m_wantedSpeed = std::clamp((std::min(m_strength, kFull) - kSlowest) / (kFull - kSlowest), 0.0f, 1.0f) * settings.runSpeed;
}

void Vexx::TurnTo(float step) {
  if (m_isPushed)
    yaw = ModAngle(yaw + std::clamp(ModAngle(m_wantedYaw - yaw), -step, step));
}

// ReduceVelocity and Accelerate. The speed to the side is lost: he always runs where he looks.
void Vexx::Accelerate(const VexxSettings& settings, const Vector& direction, float wanted) {
  constexpr float kAfterLanding = 0.25f;
  const float speed = std::max(Dot(velocity, direction), 0.0f);
  // Right after landing he can change his speed quickly.
  const bool isQuick = m_sinceLanding < kAfterLanding && m_isPushed;
  const float time = wanted > speed ? settings.speedUpTime : settings.slowDownTime * (isQuick ? 0.25f : 1);
  velocity = direction * Approach(speed, wanted, settings.runSpeed / time * kStep);
}

bool Vexx::TryToJump(const VexxSettings& settings) {
  if (m_sinceJumpPressed > settings.earlyJumpTime)
    return false;
  m_sinceJumpPressed = 1000;
  if (m_sinceLanding < settings.doubleJumpTime && action != Action::Slide) {
    // fn_8017A108: he turns at once, and keeps his speed.
    TurnTo(kPi);
    velocity = Forward() * HorizontalSpeed();
    velocity[1] = settings.doubleJumpSpeed;
    Change(Action::DoubleJump);
  } else {
    velocity[1] = settings.jumpSpeed;
    Change(Action::Jump);
  }
  onGround = false;
  m_isStuck = false;
  m_fallTime = 0;
  return true;
}

// CalculateAirborneMovement
void Vexx::ControlInAir(const VexxSettings& settings) {
  const Vector wanted = ForwardOf(m_wantedYaw) * m_wantedSpeed;
  const Vector now = {velocity[0], 0, velocity[2]};
  const Vector change = wanted - now;
  const float length = Length(change);
  if (length <= Length(now) / 50)
    return;
  const float step = std::min(length, settings.runSpeed / settings.airControlTime * kStep);
  Vector next = now + change * (step / length);
  const float speed = Length(next);
  if (speed > settings.runSpeed)
    next = next * (settings.runSpeed / speed);
  velocity = {next[0], velocity[1], next[2]};
}

// LandFromFallMode
void Vexx::Land(const VexxSettings& settings) {
  const float fallTime = m_fallTime;
  m_fallTime = 0;
  m_sinceLanding = 0;
  if (StandsOnSlide())
    return Change(Action::Slide);
  if (fallTime >= settings.hardLandingTime) {
    velocity = {};
    return Change(fallTime >= settings.splatLandingTime ? Action::LandSplat : Action::LandHard);
  }
  if (m_wantedSpeed > 0) {
    velocity = Forward() * std::min(HorizontalSpeed(), m_wantedSpeed);
    return Change(Action::Move);
  }
  velocity[1] = 0;
  Change(Action::Idle);
  m_landedSoftly = true;
}

// SlopeSlideAdvanceNormal in fn_8018a40c.cpp: like on a snowboard. He turns slowly, and his speed follows.
void Vexx::Slide(const VexxSettings& settings) {
  constexpr float kQuarter = kPi / 2;
  const float change = m_isPushed ? ModAngle(m_wantedYaw - yaw) : 0;
  const bool brakes = std::fabs(change) > 135 * kRadians;
  const Vector down = Direction(Cross(m_ground, Cross(m_ground, {0, 1, 0})), {});
  if (!brakes)
    yaw += change * settings.slideTurn;
  const float speed = Length(velocity);
  float angle = HorizontalSpeed() > 0.01f ? ModAngle(YawOf(velocity) - yaw) : 0;
  yaw = ModAngle(yaw + angle * settings.slideAutoTurn);
  angle = std::fabs(angle);
  if (angle > kQuarter)
    angle = kPi - angle;
  const Vector right = {std::cos(yaw), 0, -std::sin(yaw)};
  const Vector ahead = Direction(Cross(m_ground, right), Forward());
  const float straight = 1 - angle / kQuarter; // 1: he looks where he goes, 0: he stands across
  velocity = velocity * (1 - angle / (settings.carvingA * kQuarter)) +
             ahead * (speed * angle / (settings.carvingB * kQuarter) * straight);
  // Uphill, pushing helps less and less.
  const float away = std::fabs(ModAngle(YawOf(down) - yaw));
  const float help = std::clamp(1 - (away - 120 * kRadians) / (70 * kRadians), 0.0f, 1.0f);
  velocity = velocity + ahead * (m_strength * straight * help * settings.slideForce);
  if (brakes)
    velocity = velocity * settings.braking;
  velocity = velocity + down * settings.slideSlopeForce;
  // It leaves the surface only where the surface ends.
  velocity = velocity - m_ground * Dot(velocity, m_ground);
  const float now = Length(velocity);
  if (now > settings.slideMostSpeed)
    velocity = velocity * (settings.slideMostSpeed / now);
}

// ----- One step -----

void Vexx::Step(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls, float cameraYaw) {
  constexpr float kFastSpeed = 3;                 // above it he needs a moment to stop
  constexpr float kTurnAround = 135 * kRadians;
  const float turnStep = settings.turnSpeed * kRadians * kStep;
  ReadStick(settings, controls, cameraYaw);
  m_actionTime += kStep;
  m_sinceLanding += kStep;
  m_sinceJumpPressed = controls.jump ? 0 : m_sinceJumpPressed + kStep;

  if (action == Action::LandHard || action == Action::LandSplat) {
    if (m_actionTime >= settings.Get(action == Action::LandHard ? Clip::LandHard : Clip::LandSplat).length)
      Change(Action::Idle);
  } else if (onGround) {
    TryToJump(settings);
  }

  const float yawChange = m_isPushed ? ModAngle(m_wantedYaw - yaw) : 0;
  const auto groundDirection = [&] { return Direction(Cross(m_ground, {std::cos(yaw), 0, -std::sin(yaw)}), Forward()); };
  switch (action) {
  case Action::Idle: {
    TurnTo(turnStep);
    const float left = m_isPushed ? std::fabs(ModAngle(m_wantedYaw - yaw)) : 0;
    Accelerate(settings, Direction(velocity, groundDirection()), 0);
    if (m_wantedSpeed > 0 && (m_actionTime >= 0.15f || left < 10 * kRadians))
      Change(Action::Move);
    else if (m_landedSoftly && m_actionTime >= settings.Get(Clip::LandLight).length)
      m_landedSoftly = false;
    break;
  }
  case Action::Move:
    if (std::fabs(yawChange) > kTurnAround || (m_wantedSpeed == 0 && HorizontalSpeed() > kFastSpeed)) {
      Change(HorizontalSpeed() > kFastSpeed ? Action::Skid : Action::Idle);
      break;
    }
    TurnTo(turnStep);
    Accelerate(settings, groundDirection(), m_wantedSpeed);
    if (m_wantedSpeed == 0)
      Change(Action::Idle);
    break;
  case Action::Skid:
    Accelerate(settings, groundDirection(), 0);
    if (Length(velocity) < 0.03f)
      Change(m_wantedSpeed > 0 ? Action::Move : Action::Idle);
    break;
  case Action::Jump:
  case Action::DoubleJump:
    if (!controls.jumpHeld && m_actionTime > 0)
      velocity[1] *= settings.releasedJump;
    [[fallthrough]];
  case Action::Fall:
    TurnTo(settings.airTurnSpeed * kRadians * kStep);
    ControlInAir(settings);
    velocity[1] -= kWorldGravity * settings.gravity * kStep;
    if (velocity[1] <= -1)
      m_fallTime += kStep;
    if (velocity[1] <= 0 && action != Action::Fall)
      Change(Action::Fall);
    break;
  case Action::Slide:
    Slide(settings);
    break;
  case Action::LandHard:
  case Action::LandSplat:
    velocity = {};
    break;
  }

  const Vector before = position;
  if (action == Action::Jump || action == Action::DoubleJump || action == Action::Fall) {
    MoveInAir(world, velocity * kStep);
    // Stuck between steep surfaces: the game lets him stand there.
    constexpr float kStuckTime = 0.5f;
    if (action == Action::Fall && !onGround && m_actionTime >= kStuckTime && position[1] - before[1] >= -0.001f * kStep) {
      onGround = m_isStuck = true;
      m_ground = {0, 1, 0};
      m_isSlippery = false;
      m_fallTime = 0;
    }
    if (onGround)
      Land(settings);
  } else {
    if (Length(velocity) > 0.001f)
      m_isStuck = false;
    MoveOnGround(world, velocity * kStep);
    // Where only a part of his feet has something below it, he slips off.
    constexpr float kSlip = 0.02f, kHold = 0.025f;
    if (onGround && action == Action::Idle && Length(m_edge) * kRadius > kHold) {
      const Vector slip = Direction(m_edge, {}) * kSlip;
      if (!FindBodyHit(world, position, slip))
        position = position + slip;
    }
    if (!onGround)
      Change(Action::Fall);
    else if (StandsOnSlide() && action != Action::Slide)
      Change(Action::Slide);
    else if (!StandsOnSlide() && action == Action::Slide)
      Change(Action::Move);
  }

  m_speeds[m_nextSpeed] = std::hypot(position[0] - before[0], position[2] - before[2]) / kStep;
  m_nextSpeed = (m_nextSpeed + 1) % m_speeds.size();
  averageSpeed = 0;
  for (const float speed : m_speeds)
    averageSpeed += speed / static_cast<float>(m_speeds.size());
}

Clip Vexx::CurrentClip(const VexxSettings& settings) const {
  switch (action) {
  case Action::Idle:
    return m_landedSoftly ? Clip::LandLight : Clip::Idle;
  case Action::Move:
    return Clip::Run;
  case Action::Skid:
    return Clip::Skid;
  case Action::Jump:
  case Action::DoubleJump:
    if (velocity[1] < settings.slowingSpeed)
      return Clip::JumpSlowing;
    return action == Action::Jump ? Clip::Jump : Clip::DoubleJump;
  case Action::Fall:
    return m_fallTime >= settings.panicTime && velocity[1] < -10 ? Clip::Panic : Clip::Fall;
  case Action::LandHard:
    return Clip::LandHard;
  case Action::LandSplat:
    return Clip::LandSplat;
  case Action::Slide:
    return Clip::Slide;
  }
  return Clip::Idle;
}

} // namespace vexxed
