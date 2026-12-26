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
bool IsSlippery(const Hit& hit) { return (hit.kinds & CollisionMesh::Face::kSlippery) != 0; }
bool IsWall(const Hit& hit) { return std::fabs(hit.surface[1]) < kWalkable; } // SurfaceIsWall

} // namespace

Vector Vexx::Forward() const { return ForwardOf(yaw); }
float Vexx::HorizontalSpeed() const { return std::hypot(velocity[0], velocity[2]); }
bool Vexx::StandsOnSlide() const { return m_isSlippery && m_ground[1] < std::cos(5 * kRadians); }

bool Vexx::IsJumping() const {
  return action == Action::Jump || action == Action::DoubleJump || action == Action::LongJump || action == Action::HighJump ||
         action == Action::WallJump;
}

void Vexx::Change(Action next) {
  m_ranOffEdge = next == Action::Fall && !IsJumping() && action != Action::WallGrab;
  m_afterLongJump = (next == Action::Fall && action == Action::LongJump) ||
                    (next == Action::CrouchedSkid && (action == Action::LongJump || m_afterLongJump));
  action = next;
  if (next != Action::WallGrab)
    lean = 0;
  m_actionTime = 0;
  m_landedSoftly = false;
}

// ----- Moving through the level -----

std::optional<Vexx::BodyHit> Vexx::FindBodyHit(const SolidWorld& world, const Vector& from, const Vector& movement) const {
  std::optional<BodyHit> best;
  for (const float height : {kFeet, kMiddle, kHead}) {
    if (height == kHead && IsCrouched())
      continue;
    const auto hit = world.FindHit(from + Vector{0, height, 0}, movement, kRadius);
    if (hit && (!best || hit->fraction < best->fraction))
      best = BodyHit{*hit, height == kFeet};
  }
  return best;
}

// CanStandFromCrouch: whether there is room for his head.
bool Vexx::CanStandUp(const SolidWorld& world) const {
  return !world.FindHit(position + Vector{0, kMiddle, 0}, {0, kHead - kMiddle, 0}, kRadius);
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
  m_friction = landing->friction;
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
  m_friction = floor->friction;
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
    if (IsWall(*hit))
      m_wall = hit;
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
    if (IsWall(*hit))
      m_wall = hit;
    GoTo(world, *hit, movement);
    const bool isSlippery = IsSlippery(*hit);
    if (hit->isFoot && velocity[1] <= 0 && (hit->normal[1] >= kWalkable || (isSlippery && hit->normal[1] > 0.2f))) {
      onGround = true;
      m_ground = hit->normal;
      m_isSlippery = isSlippery;
      m_friction = hit->friction;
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

// CurrentRateOfDeceleration: also while falling, a long jump keeps its speed.
float Vexx::TopSpeed(const VexxSettings& settings) const {
  const bool isLong = action == Action::LongJump || (action == Action::Fall && m_afterLongJump);
  return isLong ? settings.longJumpSpeed : settings.runSpeed;
}

void Vexx::ReadStick(const VexxSettings& settings, const VexxControls& controls, float cameraYaw) {
  constexpr float kRest = 0.3f, kSlowest = 0.5f, kFull = 0.95f;
  m_strength = std::min(std::hypot(controls.right, controls.forward), 1.0f);
  m_isPushed = m_strength >= kRest;
  if (!m_isPushed)
    m_strength = 0;
  else
    m_wantedYaw = cameraYaw + std::atan2(-controls.right, controls.forward);
  // CalculateDesiredHorizontalVelocityScale
  m_wantedSpeed = std::clamp((std::min(m_strength, kFull) - kSlowest) / (kFull - kSlowest), 0.0f, 1.0f) * TopSpeed(settings);
}

void Vexx::TurnTo(float step) {
  if (m_isPushed)
    yaw = ModAngle(yaw + std::clamp(ModAngle(m_wantedYaw - yaw), -step, step));
}

// ReduceVelocity and AccelerateToDesiredHorizontalVelocity
void Vexx::Accelerate(const VexxSettings& settings, const Vector& direction, float wanted) {
  constexpr float kAfterLanding = 0.25f;
  const float speed = std::max(Dot(velocity, direction), 0.0f);
  // Right after landing he can change his speed quickly.
  const bool isQuick = m_sinceLanding < kAfterLanding && m_isPushed;
  const float slowDownTime = settings.slowDownTime * (isQuick ? 0.25f : 1);
  const float grip = std::min(m_friction, 1.0f) * settings.runSpeed * kStep;
  // On normal ground he always runs where he looks. On smooth ground he also keeps moving to the side for a while.
  Vector drift{};
  if (m_friction < 1) {
    drift = velocity - direction * Dot(velocity, direction);
    drift = drift - m_ground * Dot(drift, m_ground);
    const float before = Length(velocity);
    drift = drift * (before > 0 ? std::max(before - grip / slowDownTime, 0.0f) / before : 0);
  }
  velocity = direction * Approach(speed, wanted, grip / (wanted > speed ? settings.speedUpTime : slowDownTime)) + drift;
}

// AttemptToHandleCrouchButtonPress
void Vexx::PressCrouch(const VexxSettings& settings) {
  constexpr float kMoving = 1;
  if (action == Action::Idle) {
    Change(Action::Crouch);
  } else if (action == Action::Move || action == Action::Skid) {
    Change(Action::CrouchedSkid);
  } else if ((action == Action::Jump || action == Action::DoubleJump) && m_actionTime <= settings.lateCrouchTime) {
    // Both buttons at almost the same time: it does not matter which one is first.
    StartJump(settings, m_isPushed && HorizontalSpeed() > kMoving ? Action::LongJump : Action::HighJump);
  }
}

// AttemptToHandlePulseJump. After a long jump, he cannot do the next one before he has stopped or stood up.
Vexx::Action Vexx::CrouchedJump() const {
  const bool isLong = m_isPushed && !m_afterLongJump && (action != Action::Crouch || HorizontalSpeed() > 0);
  return isLong ? Action::LongJump : Action::HighJump;
}

bool Vexx::TryToJump(const VexxSettings& settings) {
  if (m_sinceJumpPressed > settings.earlyJumpTime)
    return false;
  if (action == Action::Fall)
    StartJump(settings, m_crouchHeld ? Action::LongJump : m_sinceLanding < settings.doubleJumpTime ? Action::DoubleJump : Action::Jump);
  else if (action != Action::Slide && (m_crouchHeld || action == Action::CrouchedSkid))
    StartJump(settings, CrouchedJump());
  else
    StartJump(settings, m_sinceLanding < settings.doubleJumpTime && action != Action::Slide ? Action::DoubleJump : Action::Jump);
  return true;
}

// JumpSetup, DoubleJumpSetup, LongJumpSetup, PulseJumpSetup and WallJumpSetup
void Vexx::StartJump(const VexxSettings& settings, Action jump) {
  if (jump == Action::DoubleJump || jump == Action::LongJump) {
    // fn_8017A108: he turns at once, and keeps his speed.
    TurnTo(kPi);
    velocity = Forward() * (jump == Action::LongJump ? settings.longJumpSpeed : HorizontalSpeed());
  }
  if (jump == Action::WallJump) {
    // WallJumpFacing: half way between straight away from the wall, and like a ball that bounces off it. The stick does
    // not matter.
    const Vector bounced = Direction(m_wallForward - m_wallNormal * (2 * Dot(m_wallForward, m_wallNormal)), m_wallNormal);
    yaw = YawOf(m_wallNormal + bounced);
    velocity = Forward() * settings.wallJumpSpeed;
  }
  velocity[1] = jump == Action::Jump         ? settings.jumpSpeed
                : jump == Action::DoubleJump ? settings.doubleJumpSpeed
                : jump == Action::LongJump   ? settings.longJumpUpSpeed
                : jump == Action::WallJump   ? settings.wallJumpUpSpeed
                                             : settings.highJumpSpeed;
  Change(jump);
  onGround = false;
  m_isStuck = false;
  m_fallTime = 0;
  m_pushBackTime = 0;
  m_sinceJumpPressed = 1000;
}

// CalculateAirborneMovement
void Vexx::ControlInAir(const VexxSettings& settings) {
  const Vector wanted = ForwardOf(m_wantedYaw) * m_wantedSpeed;
  const Vector now = {velocity[0], 0, velocity[2]};
  const Vector change = wanted - now;
  const float length = Length(change);
  if (length <= Length(now) / 50)
    return;
  const float most = TopSpeed(settings);
  const float step = std::min(length, most / settings.airControlTime * kStep);
  // AirControlSideAttenuation and fn_8016A95C: a long jump goes on straight ahead, and can only be steered a little.
  const bool isLong = action == Action::LongJump;
  const float ahead = isLong ? 0 : 1, aside = isLong ? 0.7f : m_afterLongJump ? 0.25f : 1;
  const Vector right = {std::cos(yaw), 0, -std::sin(yaw)};
  const Vector push = change * (step / length);
  Vector next = now + Forward() * (Dot(push, Forward()) * ahead) + right * (Dot(push, right) * aside);
  const float speed = Length(next);
  if (speed > most)
    next = next * (most / speed);
  velocity = {next[0], velocity[1], next[2]};
}

// ----- Walls -----

// JumpAdvance and WallJumpFallAdvance: he turns slowly, and only on the way up he also moves where he looks.
void Vexx::TurnInWallJump(const VexxSettings& settings) {
  if (!m_isPushed)
    return;
  float step = settings.wallJumpTurnSpeed * kRadians * kStep;
  if (action == Action::WallJump)
    step *= 1 + std::min(Dot(ForwardOf(m_wantedYaw), m_wallNormal), 0.0f); // less if he wants back to the wall
  TurnTo(step);
  if (action == Action::WallJump) {
    const Vector ahead = Forward() * HorizontalSpeed();
    velocity = {ahead[0], velocity[1], ahead[2]};
  }
}

// ShouldGrabWall. The original also tests for a steepest wall, but with a mistake, so that this never matters.
bool Vexx::CanGrabWall(const VexxSettings& settings, const SolidWorld& world, const Hit& hit) const {
  using Face = CollisionMesh::Face;
  if (!IsWall(hit) || (hit.kinds & (Face::kNoWallGrab | Face::kClimbable)) != 0)
    return false;
  const Vector away = Direction({hit.normal[0], 0, hit.normal[2]}, {});
  if (Dot(ForwardOf(m_wantedYaw), away) > 0 || Dot(m_realVelocity, away) >= 0 ||
      -Dot(Forward(), away) < std::cos(settings.wallGrabMaxAngle * kRadians))
    return false;
  // FeelAboutForWallGrabSuitability: the wall must be there for his head, his feet and both sides.
  constexpr float kReach = 0.75f;
  const Vector right = Vector{std::cos(yaw), 0, -std::sin(yaw)} * kRadius;
  for (const Vector& from : {Vector{0, kHead, 0}, right, right * -1, Vector{0, kFeet, 0}}) {
    if (!world.FindHit(position + from, hit.normal * -kReach, 0))
      return false;
  }
  return true;
}

// HandleWallCollision and GrabWall. `before`: where he was before this step, `upSpeed`: his speed then
bool Vexx::TryToGrabWall(const VexxSettings& settings, const SolidWorld& world, const Vector& before, float upSpeed) {
  constexpr float kGrabHeight = 0.51f, kGrabRadius = 0.75f;
  constexpr int kStepsBetweenWalls = 10;
  if (action == Action::HighJump || (IsFalling() && m_actionTime > settings.wallGrabFallTime) || !m_isPushed ||
      m_stepsWithoutWall < kStepsBetweenWalls || std::fabs(upSpeed) > settings.wallGrabMaxUpSpeed ||
      std::hypot(m_realVelocity[0], m_realVelocity[2]) < settings.wallGrabMinSpeed)
    return false;
  const auto grab = [&](const Hit& hit) {
    if (!CanGrabWall(settings, world, hit))
      return false;
    m_wallForward = Forward();
    m_wallNormal = Direction({hit.normal[0], 0, hit.normal[2]}, {});
    Change(Action::WallGrab);
    velocity = {};
    yaw = YawOf(m_wallNormal * -1);
    lean = -std::atan2(hit.normal[1], std::hypot(hit.normal[0], hit.normal[2]));
    m_fallTime = 0;
    return true;
  };
  if (m_wall && grab(*m_wall))
    return true;
  // A larger ball around his hands feels walls before his body touches them.
  const auto touches = world.FindTouches(before + Vector{0, kGrabHeight, 0}, position - before, kGrabRadius);
  return std::any_of(touches.begin(), touches.end(), grab);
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
  if (m_wantedSpeed > 0)
    velocity = Forward() * std::min(HorizontalSpeed(), m_wantedSpeed);
  if (m_crouchHeld) {
    velocity[1] = 0;
    return Change(Action::CrouchedSkid);
  }
  if (m_wantedSpeed > 0)
    return Change(Action::Move);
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
  constexpr float kLatestWallJump = 0.3f;         // fPLAYER_BUTTON_PRESS_DECAY_TIME: how long a pressed button waits
  constexpr float kLateJumpTime = 0.1f;           // fn_8017A524: after running off an edge, he can still jump
  const float turnStep = settings.turnSpeed * kRadians * kStep;
  ReadStick(settings, controls, cameraYaw);
  m_actionTime += kStep;
  m_sinceLanding += kStep;
  m_sinceJumpPressed = controls.jump ? 0 : m_sinceJumpPressed + kStep;
  const bool pressesCrouch = controls.crouchHeld && !m_crouchHeld;
  m_crouchHeld = controls.crouchHeld;
  if (pressesCrouch)
    PressCrouch(settings);

  if (action == Action::LandHard || action == Action::LandSplat) {
    if (m_actionTime >= settings.Get(action == Action::LandHard ? Clip::LandHard : Clip::LandSplat).length)
      Change(Action::Idle);
  } else if (IsCrouched()) {
    // The original jumps against a low ceiling, too. That could push him into it.
    if (CanStandUp(world))
      TryToJump(settings);
  } else if (action == Action::WallGrab) {
    if (m_sinceJumpPressed <= kLatestWallJump)
      StartJump(settings, Action::WallJump);
  } else if (onGround || (m_ranOffEdge && m_actionTime < kLateJumpTime)) {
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
  case Action::Crouch:
  case Action::CrouchedSkid: {
    // CrouchedIdleAdvance and CrouchedSkidAdvance. There is no crawling in the original.
    constexpr float kPushSpeed = 2, kPushTime = 0.2f;
    Accelerate(settings, action == Action::Crouch ? Direction(velocity, groundDirection()) : groundDirection(), 0);
    const bool isStopped = Length(velocity) < 0.03f;
    const bool canStandUp = CanStandUp(world);
    m_pushBackTime -= kStep;
    if (!canStandUp && (action == Action::CrouchedSkid || !m_crouchHeld))
      m_pushBackTime = kPushTime;
    else if (action == Action::Crouch && !m_crouchHeld)
      Change(Action::Idle);
    else if (action == Action::CrouchedSkid && isStopped)
      Change(m_crouchHeld ? Action::Crouch : Action::Idle);
    if (m_pushBackTime > 0)
      velocity = groundDirection() * -kPushSpeed;
    break;
  }
  case Action::Jump:
  case Action::DoubleJump:
    // The height of the other jumps does not depend on the button.
    if (!controls.jumpHeld && m_actionTime > 0)
      velocity[1] *= settings.releasedJump;
    [[fallthrough]];
  case Action::LongJump:
  case Action::HighJump:
  case Action::Fall:
  case Action::WallJump:
  case Action::WallJumpFall:
    if (action == Action::WallJump || action == Action::WallJumpFall)
      TurnInWallJump(settings);
    else
      ControlInAir(settings);
    velocity[1] -= kWorldGravity * settings.gravity * kStep;
    if (velocity[1] <= -1)
      m_fallTime += kStep;
    if (velocity[1] <= 0 && !IsFalling())
      Change(action == Action::WallJump ? Action::WallJumpFall : Action::Fall);
    break;
  case Action::WallGrab: // WallGrabAdvance: nothing pulls him down while he holds on
    if (m_actionTime >= settings.wallGrabTime)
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
  m_wall.reset();
  if (IsJumping() || IsFalling()) {
    const float upSpeed = velocity[1];
    MoveInAir(world, velocity * kStep);
    // Stuck between steep surfaces: the game lets him stand there.
    constexpr float kStuckTime = 0.5f;
    if (IsFalling() && !onGround && m_actionTime >= kStuckTime && position[1] - before[1] >= -0.001f * kStep) {
      onGround = m_isStuck = true;
      m_ground = {0, 1, 0};
      m_isSlippery = false;
      m_friction = 1;
      m_fallTime = 0;
    }
    if (onGround)
      Land(settings);
    else
      TryToGrabWall(settings, world, before, upSpeed);
  } else if (action != Action::WallGrab) {
    if (Length(velocity) > 0.001f)
      m_isStuck = false;
    MoveOnGround(world, velocity * kStep);
    // Where only a part of his feet has something below it, he slips off.
    constexpr float kSlip = 0.02f, kHold = 0.025f;
    if (onGround && (action == Action::Idle || action == Action::Crouch) && Length(m_edge) * kRadius > kHold) {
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

  m_stepsWithoutWall = m_wall ? 0 : m_stepsWithoutWall + 1;
  m_realVelocity = (position - before) * (1 / kStep);
  m_speeds[m_nextSpeed] = std::hypot(m_realVelocity[0], m_realVelocity[2]);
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
  case Action::Crouch:
    return Clip::Crouch;
  case Action::CrouchedSkid:
    return m_crouchHeld && Length(velocity) < 2 ? Clip::Crouch : Clip::CrouchedSkid;
  case Action::HighJump:
    return Clip::HighJump;
  case Action::WallGrab:
    return Clip::WallGrab;
  case Action::Jump:
  case Action::DoubleJump:
  case Action::LongJump:
  case Action::WallJump:
    if (velocity[1] < settings.slowingSpeed)
      return Clip::JumpSlowing;
    return action == Action::Jump         ? Clip::Jump
           : action == Action::DoubleJump ? Clip::DoubleJump
           : action == Action::LongJump   ? Clip::LongJump
                                          : Clip::WallJump;
  case Action::Fall:
  case Action::WallJumpFall:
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
