#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;
using namespace vexx_body;
using Action = Vexx::Action;

constexpr float kGrabHeight = 0.51f, kGrabRadius = 0.75f; // of the ball that feels walls and ledges
constexpr Vector kHangPlace = {0, -0.5f, 0.25f}; // of his body, from the middle of his hands at a ledge
constexpr float kGap = 0.005f;           // stays between him and what he touches

float Approach(float value, float wanted, float step) {
  return value < wanted ? std::min(value + step, wanted) : std::max(value - step, wanted);
}
// Leaves out what goes into the surface.
Vector Along(const Vector& movement, const Vector& normal) { return movement - normal * std::min(Dot(movement, normal), 0.0f); }
bool IsSlippery(const Hit& hit) { return (hit.kinds & CollisionMesh::Face::kSlippery) != 0; }

} // namespace

Vector Vexx::Forward() const { return ForwardOf(yaw); }
float Vexx::HorizontalSpeed() const { return std::hypot(velocity[0], velocity[2]); }
// SlidesOnSurface: how steep it is does not matter. On level ice he slides too.
bool Vexx::StandsOnSlide() const { return m_isSlippery; }

bool Vexx::IsJumping() const {
  return action == Action::Jump || action == Action::DoubleJump || action == Action::LongJump || action == Action::HighJump ||
         action == Action::WallJump || action == Action::ClimbLeap || action == Action::PoleLeap || action == Action::CarryJump;
}

void Vexx::Change(Action next) {
  if (IsGettingPower()) // GetStonePowerupExit and the others: also if something disturbs him
    power = action == Action::GetGlide ? Power::Glide : action == Action::GetStone ? Power::Stone : Power::Swim;
  // AttemptAirJump: for a moment after a fall begins he can still jump, unless it began with a jump, a hold on a wall or an attack in
  // the air. So he can after he lets go of a ledge, a wall he climbs, bars or a pole. The press that let him go does not count.
  m_ranOffEdge = (next == Action::Fall || next == Action::CarryFall) && !IsJumping() && action != Action::WallGrab &&
                 (!IsAttackingInAir() || action == Action::ThrowFireInAir);
  if (m_ranOffEdge && (IsHanging() || action == Action::PullUp || IsOnWall() || IsOnBar() || IsOnPole()))
    m_sinceJumpPressed = 1000;
  if (action == Action::BarMove)
    m_barKeepsYaw = false; // MonkeyBarForwardExit
  if ((IsOnWall() && action != Action::ClimbLeapStart && action != Action::ClimbCatch) || action == Action::BarHangLeft || action == Action::BarHangRight)
    m_climbDelay = 0.5f; // ClimbExit, ClimbDownExit and MonkeyBarIdleExit
  m_afterLongJump = (next == Action::Fall && action == Action::LongJump) ||
                    (next == Action::CrouchedSkid && (action == Action::LongJump || m_afterLongJump));
  if (next >= Action::Slash1 && next <= Action::ThrowFire && !IsSlashing())
    m_slashSpeed = HorizontalSpeed();
  if (next == Action::Slash1)
    m_struck.reset();
  if (next == Action::Charge)
    m_wasReleased = false;
  if ((action >= Action::Slash1 && action <= Action::Launch && action != Action::Charge && action != Action::ChargeHold) || action == Action::ThrowFire ||
      (action >= Action::Uppercut && action <= Action::GroundBlast))
    FindTarget();
  const Action before = std::exchange(action, next);
  if (next != Action::WallGrab && !IsSwimming() && !IsGliding())
    lean = 0;
  if (before >= Action::Glide && before <= Action::GlideBrake && !IsGliding())
    bank = 0;
  m_actionTime = 0;
  m_clipStart = 0;
  m_movingHand = -1;
  m_turn.reset();
  m_dash.reset();
  if (next != Action::Fall && next != Action::Jump)
    m_fromSlide = false;
  else if (before == Action::Slide)
    m_fromSlide = true;
  m_landedSoftly = false;
  if (next == Action::Move && before != Action::Move)
    m_gaitSpeed = m_wantedSpeed;
  m_balance.reset();
  m_twitch.reset();
  m_untilTwitch = -1;
  m_isBounce = false;
}

void Vexx::LetTwitch(bool on) {
  m_mayTwitch = on;
  m_untilTwitch = -1;
}

// FlyAdvance
void Vexx::Fly(const VexxSettings& settings, const VexxControls& controls, float cameraYaw) {
  constexpr float kUpSpeed = 10, kFast = 4; // fFlyVerticalVelocity
  ReadStick(settings, controls, cameraYaw);
  const float times = controls.flyFast ? kFast : 1;
  if (m_isPushed)
    yaw = ModAngle(m_wantedYaw); // at once
  velocity = Forward() * (m_wantedSpeed * times);
  if (controls.flyByAxes) { // forward is along z, and so he flies backwards
    yaw = 0;
    const float speed = m_isPushed ? TopSpeed(settings) * times : 0;
    velocity = {controls.right * speed, 0, controls.forward * speed};
  }
  velocity[1] = controls.flyUp * kUpSpeed * times;
  position = position + velocity * kStep;
  onGround = false;
  m_fallTime = 0;
}

// FlySetup and FlyExit
void Vexx::SetFlying(bool on) {
  if (on) {
    if (IsDying() || action == Action::Celebrate)
      return;
    velocity = {};
    onGround = false;
    lean = bank = bob = 0;
    m_wall.reset();
    m_fallTime = 0;
    Change(Action::Fly);
  } else if (action == Action::Fly) {
    velocity = {};
    onGround = false;
    m_fallTime = 0;
    Change(Action::Fall);
  }
}

// BeginIdleTwitchAnim and GetRandomIdleTwitchAnimMode
void Vexx::Twitch(const VexxSettings& settings) {
  constexpr Clip kUsual[] = {Clip::LookAround, Clip::ScratchEar, Clip::Startle, Clip::LookLeft, Clip::LookRight};
  constexpr Clip kOfWorlds[][2] = {{Clip::LookAround, Clip::LookAtClaws}, {Clip::ScratchEar, Clip::ScratchEar}, {Clip::Scout, Clip::Scout},
                                   {Clip::LookRight, Clip::LookRight},    {Clip::LookLeft, Clip::LookLeft},     {Clip::Startle, Clip::Startle}};
  const auto random = [&](float low, float high) { return low + (high - low) * static_cast<float>(m_random() - 1) / static_cast<float>(m_random.max()); };
  if (m_twitch) {
    if ((m_twitchTime += kStep) >= settings.Get(*m_twitch).length)
      m_twitch.reset();
    return;
  }
  if (!m_mayTwitch || m_landedSoftly || m_balance)
    return;
  if (m_untilTwitch < 0)
    m_untilTwitch = random(settings.leastTwitchTime, settings.mostTwitchTime);
  if ((m_untilTwitch -= kStep) > 0)
    return;
  m_untilTwitch = -1;
  m_twitchTime = 0;
  const bool isOfWorld = random(0, 100) < settings.worldTwitchChance && m_world >= 1 && m_world <= static_cast<int>(std::size(kOfWorlds));
  m_twitch = isOfWorld ? kOfWorlds[m_world - 1][m_random() % 2] : kUsual[m_random() % std::size(kUsual)];
}

// ----- Moving through the level -----

std::optional<Vexx::BodyHit> Vexx::FindBodyHit(const SolidWorld& world, const Vector& from, const Vector& movement) const {
  // SetCollisionForMode: while he holds on to something, only a smaller ball at his head counts.
  constexpr float kHoldingRadius = 0.21f;
  const bool isHolding = IsHanging() || IsOnWall();
  std::optional<BodyHit> best;
  // In the water he lies on his stomach, and under water a larger ball protects his head: SetCollisionForMode
  if (IsSwimming() && action != Action::LeapToShore) {
    constexpr float kHeadRadius = 0.525f;
    for (const float height : {kFeet, kMiddle, kHead}) {
      const auto hit = world.FindHit(from + Ahead() * height, movement, height == kHead && !IsAtSurface() ? kHeadRadius : kRadius);
      if (hit && (!best || hit->fraction < best->fraction))
        best = BodyHit{*hit, false};
    }
    return best;
  }
  for (const float height : {kFeet, kMiddle, kHead}) {
    if (height == kHead ? IsCrouched() || action == Action::BarMove : isHolding)
      continue;
    const auto hit = world.FindHit(from + Vector{0, height, 0}, movement, isHolding ? kHoldingRadius : kRadius);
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
  groundTypes = landing->types;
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
  groundTypes = floor->types;
  m_edge = isEdge ? Vector{floor->normal[0], 0, floor->normal[2]} : Vector{};
  // HandleFootSphereCollision: he moves along what his feet touch. Only where that is too steep, the surface that ends there counts.
  m_ground = height < kWalkable && isEdge && floor->surface[1] >= kWalkable ? floor->surface : floor->normal;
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
    if (IsWall(*hit)) {
      m_wall = hit;
      m_wallTypes = hit->types;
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
  if (!onGround && isBlocked && Length(m_edge) == 0 && Length(position - start) < 0.01f)
    if (const auto below = FindBodyHit(world, start, {0, -kStepHeight, 0}); below && below->isFoot && below->normal[1] >= kWalkable) {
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
    if (IsWall(*hit)) {
      m_wall = hit;
      m_wallTypes = hit->types;
    }
    GoTo(world, *hit, movement);
    const bool isSlippery = IsSlippery(*hit);
    if (((hit->isFoot && (hit->normal[1] >= kWalkable || (isSlippery && hit->normal[1] > 0.2f))) || (!hit->isFoot && action == Action::CancelJump && hit->normal[1] > 0.94f)) && velocity[1] <= 0) {
      onGround = true;
      m_ground = hit->normal;
      m_isSlippery = isSlippery;
      m_friction = hit->friction;
      groundTypes = hit->types;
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
  if (action == Action::ClimbLeap)
    return settings.climbLeapSpeed;
  constexpr float kFlySpeed = 15; // fMaxHVelocityFly
  if (action == Action::Fly)
    return kFlySpeed;
  if (action == Action::Push)
    return settings.pushSpeed;
  if (action >= Action::Lift && action <= Action::Throw)
    return settings.carrySpeed;
  if (IsStone() && !IsJumping()) // CurrentRateOfDeceleration: when he jumps, he is not faster than usual
    return settings.stoneSpeed;
  const bool isLong = action == Action::LongJump || (action == Action::Fall && m_afterLongJump);
  if (m_isBurning && (action == Action::Idle || action == Action::Move)) // CurrentRateOfDeceleration
    return settings.runSpeed * settings.burningSpeed;
  return isLong ? settings.longJumpSpeed : settings.runSpeed;
}

void Vexx::ReadStick(const VexxSettings& settings, const VexxControls& controls, float cameraYaw) {
  constexpr float kRest = 0.3f, kSlowest = 0.5f, kFull = 0.95f;
  m_strength = std::min(std::hypot(controls.right, controls.forward), 1.0f);
  m_side = controls.right;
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
  // CurrentMaxHorizontalVelocity
  constexpr float kCrouchedTime = 1, kFastCrouchedTime = 0.25f;
  const float slowDownTime = action == Action::CrouchedSkid ? (HorizontalSpeed() > settings.runSpeed ? kFastCrouchedTime : kCrouchedTime)
                                                            : settings.slowDownTime * (isQuick ? 0.25f : 1);
  const float grip = std::min(m_friction, 1.0f) * (IsStone() ? settings.stoneSpeed : settings.runSpeed) * kStep;
  // On normal ground he always runs where he looks. On smooth ground he also keeps moving to the side for a while.
  Vector drift{};
  if (m_friction < 1) {
    drift = velocity - direction * Dot(velocity, direction);
    drift = drift - m_ground * Dot(drift, m_ground);
    const float before = Length(velocity);
    drift = drift * (before > 0 ? std::max(before - grip / slowDownTime, 0.0f) / before : 0);
  }
  velocity = direction * Approach(speed, wanted, grip / (wanted <= speed ? slowDownTime : IsStone() ? settings.stoneSpeedUpTime : settings.speedUpTime)) + drift;
}

// CanGoToFirstPersonMode
bool Vexx::StartLooking() {
  if (action == Action::SurfaceIdle || HangsStill())
    return true;
  if (action != Action::Idle || !onGround)
    return false;
  velocity = {};
  Change(Action::LookAround);
  return true;
}

// AttemptToHandleCrouchButtonPress
void Vexx::PressCrouch(const VexxSettings& settings) {
  constexpr float kMoving = 1;
  if (action == Action::Idle || IsSneaking()) {
    Change(Action::Crouch);
  } else if (action == Action::Move && m_gaitSpeed < settings.walkSpeed) {
    Change(Action::Crouch); // modes 2 and 3, SNEAK and WALK: he crouches where he is. Only from a jog or a run he skids
  } else if (action == Action::Move || action == Action::Skid) {
    Change(Action::CrouchedSkid);
  } else if (!IsStone() && (action == Action::Jump || action == Action::DoubleJump) && m_actionTime <= settings.lateCrouchTime) {
    m_sinceCrouchPressed = 1000;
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
  if (m_sinceJumpPressed > settings.earlyJumpTime || action == Action::Lift || action == Action::Throw)
    return false;
  if (m_carries) {
    StartJump(settings, Action::CarryJump);
    return true;
  }
  if (IsStone())
    StartJump(settings, Action::Jump); // he is too heavy for the others
  else if (action == Action::Fall)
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
    // TurnPlayerToDesiredYawAndMaintainVelocityInDirectionOfTravel: he turns at once, and keeps his speed.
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
                : jump == Action::CarryJump  ? settings.carryJumpSpeed
                : jump == Action::LongJump   ? settings.longJumpUpSpeed
                : jump == Action::WallJump   ? settings.wallJumpUpSpeed
                                             : settings.highJumpSpeed;
  Change(jump);
  m_jumpedOffClimb = false;
  onGround = false;
  m_isStuck = false;
  m_fallTime = 0;
  m_pushBackTime = 0;
  m_climbDelay = 0.1f; // JumpSetup and the others
  m_sinceJumpPressed = 1000;
}

// CalculateAirborneMovement
void Vexx::ControlInAir(const VexxSettings& settings) {
  // UpdateAirControlLockout: a lock of -1 does not run out. After any other one, a tenth of what is missing comes back in each step.
  constexpr float kUntilHeLands = -1, kComesBack = 0.1f, kNear = 0.001f;
  if (m_lockedFor != kUntilHeLands) {
    m_lockedFor = std::max(m_lockedFor - kStep, 0.0f);
    if (m_lockedFor <= 0)
      m_airControl = 1 - m_airControl < kNear ? 1 : m_airControl + (1 - m_airControl) * kComesBack;
  }
  if (m_lockedFor > 0)
    return;
  // On the way back to a wall that moves, he counts from its speed.
  const bool isBeside = action == Action::ClimbLeap || (m_jumpedOffClimb && (action == Action::WallJump || action == Action::WallJumpFall));
  const Vector kept = isBeside ? Vector{m_keptSpeed[0], 0, m_keptSpeed[2]} : Vector{};
  const Vector wanted = ForwardOf(m_wantedYaw) * m_wantedSpeed;
  const Vector now = Vector{velocity[0], 0, velocity[2]} - kept;
  const Vector change = wanted - now;
  const float length = Length(change);
  if (length <= Length(now) / 50)
    return;
  const float most = TopSpeed(settings);
  // Also not in the original: back to a wall that he climbed he is quicker, or he would arrive 5 lower.
  constexpr float kBackToClimb = 2.5f;
  const bool isBack = isBeside && action != Action::ClimbLeap && Dot(wanted, m_wallNormal) < 0;
  const float step = std::min(length, most / settings.airControlTime * kStep * (isBack ? kBackToClimb : 1));
  // AirControlSideAttenuation and AirControlAttenuation: a long jump goes on straight ahead, and can only be steered a little.
  const bool isLong = action == Action::LongJump;
  constexpr float kFast = 20;
  const float slide = m_fromSlide ? 0.2f + 0.3f * (1 - std::min(HorizontalSpeed(), kFast) / kFast) : 1;
  const float ahead = isLong ? 0 : m_airControl * slide;
  const float aside = isLong ? 0.7f : m_afterLongJump ? 0.25f : (IsStone() ? settings.stoneSideControl : m_airControl) * slide;
  const Vector right = {std::cos(yaw), 0, -std::sin(yaw)};
  const Vector push = change * (step / length);
  Vector next = now + Forward() * (Dot(push, Forward()) * ahead) + right * (Dot(push, right) * aside);
  const float speed = Length(next);
  if (speed > most)
    next = next * (most / speed);
  velocity = {next[0] + kept[0], velocity[1], next[2] + kept[2]};
}

// ----- Walls -----

// JumpAdvance and WallJumpFallAdvance: he turns slowly, and only on the way up he also moves where he looks.
void Vexx::TurnInWallJump(const VexxSettings& settings, const SolidWorld& world) {
  if (!m_isPushed)
    return;
  // Not in the original: there he cannot come back to a wall that he climbed, because he turns too slowly.
  if (m_jumpedOffClimb) {
    TurnTo(settings.turnSpeed * kRadians * kStep);
    ControlInAir(settings);
    if (Dot(ForwardOf(m_wantedYaw), m_wallNormal) < 0 && Dot(velocity - m_keptSpeed, m_wallNormal) < 0)
      PullToWall(world); // as in a leap along it
    return;
  }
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
  if (!IsWall(hit) || (hit.kinds & (Face::kNoWallGrab | Face::kClimbable | Face::kMonkeyBar)) != 0)
    return false;
  const Vector away = Direction({hit.normal[0], 0, hit.normal[2]}, {});
  if (Dot(ForwardOf(m_wantedYaw), away) > 0 || Dot(m_realVelocity, away) >= 0 ||
      -Dot(Forward(), away) < std::cos(settings.wallGrabMaxAngle * kRadians))
    return false;
  // FeelAboutForWallGrabSuitability: the wall must be there for his head, his feet and both sides.
  constexpr float kReach = 0.75f;
  const Vector right = RightOf(yaw) * kRadius;
  for (const Vector& from : {Vector{0, kHead, 0}, right, right * -1, Vector{0, kFeet, 0}}) {
    if (!world.FindHit(position + from, hit.normal * -kReach, 0))
      return false;
  }
  return true;
}

// The other half of ShouldGrabWall: what does not depend on the wall. `upSpeed`: his speed before he touched it
bool Vexx::MayGrabWalls(const VexxSettings& settings, float upSpeed) const {
  constexpr int kStepsBetweenWalls = 10;
  return action != Action::HighJump && action != Action::ClimbLeap && action != Action::PoleLeap && !(IsFalling() && m_actionTime > settings.wallGrabFallTime) && m_isPushed &&
         m_stepsWithoutWall >= kStepsBetweenWalls && std::fabs(upSpeed) <= settings.wallGrabMaxUpSpeed &&
         std::hypot(m_realVelocity[0], m_realVelocity[2]) >= settings.wallGrabMinSpeed;
}

void Vexx::GrabWall(const Hit& hit) {
  m_wallForward = Forward();
  m_wallNormal = Direction({hit.normal[0], 0, hit.normal[2]}, {});
  Change(Action::WallGrab);
  velocity = {};
  yaw = YawOf(m_wallNormal * -1);
  lean = -std::atan2(hit.normal[1], std::hypot(hit.normal[0], hit.normal[2]));
  m_fallTime = 0;
}

// HandleCollisionToActor: what he does when he touches something in the air. `before`: where he was before this step
bool Vexx::TryToGrab(const VexxSettings& settings, const SolidWorld& world, const Vector& before, float upSpeed) {
  const bool mayGrabWalls = MayGrabWalls(settings, upSpeed);
  const bool mayGrabLedges = !IsStone() && velocity[1] <= 0 && m_grabDelay <= 0;
  const bool mayClimb = action != Action::HighJump && action != Action::ClimbLeap && action != Action::PoleLeap && m_climbDelay <= 0;
  if (!mayGrabWalls && !mayGrabLedges && !mayClimb)
    return false;
  // HandleWallCollision: GrabCliff(..., 1.0f). A wall that he only touches needs more room below him than one he reaches for.
  constexpr float kDeeper = 1;
  if (mayClimb && m_wall && GrabToClimb(world, *m_wall, kDeeper))
    return true;
  if (mayGrabWalls && m_wall && CanGrabWall(settings, world, *m_wall)) {
    GrabWall(*m_wall);
    return true;
  }
  // A larger ball around his hands feels walls before his body touches them.
  for (const Hit& hit : world.FindTouches(before + Vector{0, kGrabHeight, 0}, position - before, kGrabRadius)) {
    if (mayClimb && IsWall(hit) && GrabToClimb(world, hit, kDeeper))
      return true;
    if (mayGrabWalls && CanGrabWall(settings, world, hit)) {
      GrabWall(hit);
      return true;
    }
    if (mayGrabLedges && TryToGrabLedge(world, hit))
      return true;
  }
  return false;
}

// GrabLedge: what the ball around his hands meets on the way down. No mode is asked for.
bool Vexx::GrabLedgeNear(const SolidWorld& world, const Vector& before) {
  if (IsStone() || velocity[1] > 0 || m_grabDelay > 0 || m_carries)
    return false;
  for (const Hit& hit : world.FindTouches(before + Vector{0, kGrabHeight, 0}, position - before, kGrabRadius))
    if (TryToGrabLedge(world, hit))
      return true;
  return false;
}

// ----- Ledges -----

// JinxCanStandHere
bool Vexx::CanStandAt(const SolidWorld& world, const Vector& place, float deeper) const {
  constexpr float kBelow = 0.9f, kThin = 0.05f;
  const auto floor = world.FindHit(place, {0, -kBelow - deeper, 0}, kThin);
  return floor && (floor->kinds & CollisionMesh::Face::kClimbable) == 0;
}

// GrabLedge
bool Vexx::TryToGrabLedge(const SolidWorld& world, const Hit& hit) {
  constexpr float kRoomBelow = 1.6f, kThin = 0.1f, kHandAside = 0.3f;
  if (Length(hit.edge) == 0)
    return false;
  // Nothing else is in between. The way ends at the edge itself, so it can just reach one of its own surfaces.
  constexpr float kAtEnd = 0.99f;
  const Vector start = position + Vector{0, kGrabHeight, 0};
  const auto between = world.FindHit(start, hit.point - start, 0);
  if (between && between->fraction < kAtEnd && (between->object != hit.object || Dot(between->surface, hit.surface) < 0.999f))
    return false;
  const auto below = world.FindHit({position[0], hit.point[1], position[2]}, {0, -kRoomBelow, 0}, kThin);
  if ((below && (below->kinds & CollisionMesh::Face::kClimbable) == 0) || CanStandAt(world, position))
    return false;
  const Vector way = hit.point - position;
  const Vector right = {-way[2], 0, way[0]};
  const Vector aside = hit.edge * (Dot(right, hit.edge) < 0 ? -kHandAside : kHandAside);
  LedgeHands hands;
  if (!hands.Grab(world, hit.point - aside, hit.point + aside))
    return false;
  // The original also grabs if the way to there is blocked, or if he can stand there. Then he lets go at once.
  const float nextYaw = hands.Yaw(yaw);
  const Vector place = hands.Middle() + Turned(kCatchPlace, nextYaw);
  const Vector up = {0, kHangPlace[1] - kCatchPlace[1] + kHead, 0}; // of his head, when he hangs there
  if (world.FindHit(position, place - position, 0) || world.FindHit(place, up, 0) || CanStandAt(world, place))
    return false;
  m_hands = hands;
  Change(Action::LedgeHang);
  yaw = nextYaw;
  m_belowHands = kCatchPlace;
  position = place;
  velocity = {};
  m_fallTime = 0;
  return true;
}

// MovePlayerWhileShimmyingOrClimbing: a little back, to the side, and forward again. If something is in the way, he stays.
bool Vexx::MoveTo(const SolidWorld& world, const Vector& place, float backward) {
  const Vector back = Forward() * -backward, way = place - position;
  if (FindBodyHit(world, position, back) || FindBodyHit(world, position + back, way))
    return false;
  const auto ahead = FindBodyHit(world, position + back + way, back * -1);
  position = place + (ahead ? back * (1 - ahead->fraction) : Vector{});
  return true;
}

// BlendRelativeHandMidpoint. `target`: where his body belongs, from the middle of his hands
bool Vexx::FollowHands(const SolidWorld& world, const Vector& middle, const Vector& target, float backward) {
  constexpr float kBlend = 0.1f;
  m_belowHands = m_belowHands + (target - m_belowHands) * kBlend;
  return MoveTo(world, middle + Turned(m_belowHands, yaw), backward);
}

void Vexx::FollowLedge(const SolidWorld& world) {
  constexpr float kBack = 0.25f;
  FollowHands(world, m_hands.Middle(), kHangPlace, kBack);
  yaw = m_hands.Yaw(yaw);
}

void Vexx::LetGo(float back, float up) {
  Change(Action::Fall);
  velocity = Forward() * -back + Vector{0, up, 0};
}

// CanPullupFromLedge: whether there is room above the ledge.
bool Vexx::CanPullUp(const SolidWorld& world) const {
  constexpr float kThin = 0.15f;
  const Vector ahead = Forward();
  return !world.FindHit(position, {0, 1.6f, 0}, kThin) &&
         !world.FindHit(position + Vector{0, 0.8f, 0} + ahead * 0.3f, {0, 0.8f, 0}, kThin) &&
         !world.FindHit(position + Vector{0, 0.9f, 0}, ahead * 0.4f, kThin);
}

// AttemptToHandleJumpButtonPress, LedgeHangLetGoAndFall and LedgePullupSetup
void Vexx::PressJumpAtLedge(const SolidWorld& world, const VexxControls& controls) {
  constexpr float kPulledBack = 0.3f, kDropBack = 0.3f, kDropSpeed = 0.1f, kDropDelay = 0.5f;
  if (controls.forward < -kPulledBack) {
    const Vector back = Forward() * -kDropBack;
    const auto behind = world.FindHit(position + Vector{0, kHead, 0}, back, kRadius);
    position = position + back * (behind ? behind->fraction : 1);
    LetGo(kDropSpeed, 0);
    m_grabDelay = kDropDelay;
  } else if (CanPullUp(world)) {
    constexpr float kBelowHands = 0.7f;
    m_hungAt = position;
    m_pullUpPart = 0;
    position = m_hands.Middle() - Vector{0, kBelowHands, 0};
    m_pullUpStart = position[1];
    Change(Action::PullUp);
  } else {
    return;
  }
  m_sinceJumpPressed = 1000;
}

// LedgeHangAdvance and LedgeShimmyCommonAdvance
void Vexx::Hang(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kPushed = 0.5f, kStart = 0.25f, kReachTime = 0.3f;
  // CheckHandsAreNotTooFarApartReleaseIfTheyAre
  constexpr float kWidest = 1.43f, kLongest = 1;
  const Vector &left = m_hands.Place(LedgeHands::kLeft), &right = m_hands.Place(LedgeHands::kRight);
  if (m_actionTime >= kReachTime && (Length(left - right) > kWidest || Length(left - position) > kLongest || Length(right - position) > kLongest))
    return LetGo(4, 0);
  if (action == Action::LedgeHang) {
    // The original does not move him in this time, and then all at once.
    if (m_actionTime < kStart)
      return FollowLedge(world);
  } else if ((action == Action::ShimmyLeft ? -controls.right : controls.right) < kPushed) {
    return Change(Action::LedgeHang);
  } else {
    MoveHand(settings, world);
  }
  if (CanStandAt(world, position) || !m_hands.Hold(world))
    return LetGo(5, 5);
  FollowLedge(world);
  if (action == Action::LedgeHang && std::fabs(controls.right) >= kPushed)
    return Change(controls.right < 0 ? Action::ShimmyLeft : Action::ShimmyRight);
  // Pulled back: down onto a wall below the ledge that he can climb
  constexpr float kDownReach = 0.5f;
  if (action == Action::LedgeHang && controls.forward < -kPushed) {
    if (const auto wall = world.FindHit(position, Forward() * kDownReach, 0))
      GrabToClimb(world, *wall);
  }
}

// LedgeShimmyLeftAdvance and LedgeShimmyRightAdvance: one hand after the other goes to where it is in the animation.
void Vexx::MoveHand(const VexxSettings& settings, const SolidWorld& world) {
  constexpr float kFirstHand = 0.467f; // from a note in both animations: then the other hand moves
  constexpr float kScale = 1.1f, kLeast = 0.01f;
  const bool toLeft = action == Action::ShimmyLeft;
  const auto& clip = settings.Get(toLeft ? Clip::ShimmyLeft : Clip::ShimmyRight);
  const auto& hands = toLeft ? settings.ledge.left : settings.ledge.right;
  const float time = std::fmod(m_actionTime * clip.speed, clip.length);
  const LedgeHands::Side side = (time < kFirstHand) == toLeft ? LedgeHands::kLeft : LedgeHands::kRight;
  const float at = time / clip.length * static_cast<float>(hands.size() - 1);
  const std::size_t first = std::min(static_cast<std::size_t>(at), hands.size() - 2);
  const float amount = at - static_cast<float>(first);
  const float wanted = (hands[first][side] * (1 - amount) + hands[first + 1][side] * amount) * kScale;
  const Vector now = m_hands.Place(side) - position;
  const float distance = std::hypot(now[0], now[2]) * (side == LedgeHands::kLeft ? -1.0f : 1.0f);
  // Only in the direction in which he moves
  const float step = toLeft ? std::min(wanted - distance, 0.0f) : std::max(wanted - distance, 0.0f);
  if (std::fabs(step) >= kLeast)
    m_hands.Move(world, side, step, position, yaw);
}

// LedgePullupAdvance: his animation carries him.
void Vexx::PullUp(const VexxSettings& settings, const SolidWorld& world) {
  const float part = m_actionTime / settings.Get(Clip::PullUp).length;
  // LedgePullupAdvance: something solid touches him after the first moment. He falls back from the ledge.
  constexpr float kFirstTime = 0.2f;
  const float height = m_pullUpStart + At(settings.ledge.pullUp, part);
  // The wall that he climbs past does not count here: only what has come over his head since he began (CanPullUp).
  constexpr float kThin = 0.15f;
  if (m_actionTime > kFirstTime && height > position[1] && world.FindHit(position + Vector{0, kHead, 0}, {0, height - position[1], 0}, kThin))
    return LetGo(5, 5);
  position[1] = height;
  m_pullUpPart = std::min(part, 1.0f);
  m_pullUpHeight = At(settings.ledge.pullUp, 1);
  if (part < 1)
    return;
  onGround = true;
  m_ground = {0, 1, 0};
  m_isSlippery = false;
  m_friction = 1;
  Change(m_crouchHeld ? Action::Crouch : Action::Idle);
}

std::optional<std::array<Vector, 2>> Vexx::PullUpEnds() const {
  if (action != Action::PullUp)
    return std::nullopt;
  return std::array{m_hungAt, Vector{position[0], m_pullUpStart + m_pullUpHeight, position[2]}};
}

Vector Vexx::CameraTarget() const {
  if (action == Action::FallToDeath)
    return {position[0], m_fallHeight, position[2]};
  const auto ends = PullUpEnds();
  if (!ends)
    return position;
  const auto smooth = [](float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
  };
  constexpr float kUpUntil = 0.6f, kOverFrom = 0.4f;
  const float up = smooth(m_pullUpPart / kUpUntil), over = smooth((m_pullUpPart - kOverFrom) / (1 - kOverFrom));
  const Vector way = (*ends)[1] - (*ends)[0];
  return (*ends)[0] + Vector{way[0] * over, way[1] * up, way[2] * over};
}

// LandFromFallMode
void Vexx::Land(const VexxSettings& settings) {
  LockAirControl(0);
  // HandleFootSphereCollision, case 32: who fell off a slide slides on, without a landing. The slide ends by its own rule.
  if (action == Action::Fall && m_fromSlide && !StandsOnSlide()) {
    m_fallTime = 0;
    Change(Action::Slide);
    m_noCarving = m_slideOffTime = m_slideOffLimit = m_slideAirTime = 0;
    m_slidesBackwards = false;
    return;
  }
  // HandleFootSphereCollision, cases 56 and 85: out of the ground blast and the high jump he just stands, however long he fell.
  if (action == Action::GroundBlast || action == Action::HighJump) {
    m_fallTime = 0;
    m_sinceLanding = 0;
    if (StandsOnSlide())
      return StartSlide(settings);
    velocity[1] = 0;
    return Change(Action::Idle);
  }
  const float fallTime = m_fallTime;
  const bool dives = action == Action::Dive;
  m_fallTime = 0;
  m_sinceLanding = 0;
  HurtByFall(settings, fallTime);
  if (IsDying())
    return;
  if (StandsOnSlide())
    return StartSlide(settings);
  // With the stick pushed he has the wanted speed at once, also if he was slower in the air. The original takes the direction in
  // which he last walked; the port takes the one he looks in.
  if (m_isPushed) {
    const Vector ahead = Forward();
    velocity = velocity + ahead * (m_wantedSpeed - Dot(velocity, ahead));
  }
  if (dives) {
    velocity = {};
    return Change(Action::DiveLand);
  }
  // A hard landing comes before everything else, so what he carries falls out of his hands.
  if (fallTime >= settings.hardLandingTime) {
    velocity = {};
    DropWhenBusy();
    return Change(fallTime >= settings.splatLandingTime ? Action::LandSplat : Action::LandHard);
  }
  if (m_carries) {
    velocity[1] = 0;
    return Change(m_wantedSpeed > 0 ? Action::CarryWalk : Action::CarryIdle);
  }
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

// SlideDownSlope: he begins with a push, and backwards if he looks up.
void Vexx::StartSlide(const VexxSettings& settings) {
  constexpr float kSteepest = 60, kLeast = 10;
  const float slope = std::acos(std::clamp(m_ground[1], -1.0f, 1.0f)) / kRadians;
  const Vector down = Direction({m_ground[0], 0, m_ground[2]}, Forward());
  const float push = (slope - kLeast) / kSteepest * 5 + 1;
  constexpr float kAlmostLevel = 5; // degrees
  if (slope > kAlmostLevel) {
    if (Length(velocity) < push)
      velocity = down * push;
  } else if (const float speed = HorizontalSpeed(); speed < settings.slideLeastSpeed) {
    // Nothing pulls him there: he goes on where he went, or where he looks, and not slower than this.
    constexpr float kMoves = 0.01f;
    const Vector way = speed > kMoves ? Vector{velocity[0] / speed, 0, velocity[2] / speed} : Forward();
    velocity = {way[0] * settings.slideLeastSpeed, velocity[1], way[2] * settings.slideLeastSpeed};
  }
  Change(Action::Slide);
  m_noCarving = m_slideOffTime = m_slideOffLimit = m_slideAirTime = 0;
  m_slidesBackwards = slope > kAlmostLevel && Dot(Forward(), down) < 0;
}

// IdleAdvance and SkidToStopAdvance: he lifts a knee, turns on one foot, and puts the other one down.
void Vexx::TurnFeet() {
  constexpr float kLeast = 10 * kRadians, kAlmost = 110 * kRadians;
  const float turn = m_isPushed ? ModAngle(m_wantedYaw - yaw) : 0;
  if (m_isPushed) {
    if (std::fabs(turn) >= kLeast && m_turn != Clip::TurnKneeUp)
      m_turn = turn < 0 ? Clip::TurnRight : Clip::TurnLeft;
  } else if (m_turn && m_turn != Clip::TurnLowerKnee) {
    m_turn = Clip::TurnLowerKnee;
    m_actionTime = 0;
  }
  if ((m_turn == Clip::TurnLeft || m_turn == Clip::TurnRight) && m_wantedSpeed == 0 && std::fabs(turn) < kAlmost)
    m_turn = Clip::TurnKneeUp;
}

// SlopeSlideAdvanceNormal: like on a snowboard. He turns slowly, and his speed follows.
void Vexx::Slide(const VexxSettings& settings) {
  constexpr float kQuarter = kPi / 2;
  const float change = m_isPushed ? ModAngle(m_wantedYaw - yaw) : 0;
  m_slideTurn = change;
  const bool brakes = std::fabs(change) > 135 * kRadians;
  const Vector down = Direction(Cross(m_ground, Cross(m_ground, {0, 1, 0})), {});
  if (!brakes)
    yaw += change * settings.slideTurn;
  constexpr float kEighth = kPi / 4, kSlow = 3, kNoCarving = 0.4f;
  const float fromDown = std::fabs(ModAngle(YawOf(down) - yaw));
  if (m_slidesBackwards && fromDown < kEighth)
    m_slidesBackwards = false;
  else if (fromDown > 3 * kEighth && Length(velocity) < kSlow)
    m_slidesBackwards = true;
  m_noCarving = m_slidesBackwards ? kNoCarving : m_noCarving - kStep;
  const bool carves = m_noCarving <= 0;
  const float speed = Length(velocity);
  float angle = HorizontalSpeed() > 0.01f ? ModAngle(YawOf(velocity) - yaw) : 0;
  if (carves)
    yaw = ModAngle(yaw + angle * settings.slideAutoTurn);
  angle = std::fabs(angle);
  if (angle > kQuarter)
    angle = kPi - angle;
  const Vector right = {std::cos(yaw), 0, -std::sin(yaw)};
  const Vector ahead = Direction(Cross(m_ground, right), Forward());
  const float straight = 1 - angle / kQuarter; // 1: he looks where he goes, 0: he stands across
  if (carves)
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

Vector Vexx::Way() const { return velocity * kStep + m_drift; }

// CRegion::ApplyTo, and UpdateBasicPhysics in Actor.cpp
void Vexx::FollowPush(const VexxSettings& settings, const SolidWorld& world) {
  if (m_regionPush.IsNothing())
    return;
  m_sincePush = 0;
  const float weight = IsSwimming() ? 0 : Weight(settings, world), before = velocity[1];
  const Vector gained = (m_regionPush.force + m_regionPush.dragForce * settings.waterArea) * (kStep / settings.mass);
  m_drift = m_regionPush.movement * kStep;
  if (m_regionPush.speed)
    velocity = *m_regionPush.speed - Vector{0, weight, 0};
  velocity = velocity + gained;
  if (!onGround)
    return;
  // It must be stronger than his weight, and than what keeps him on the ground.
  constexpr float kStanding = 0.01f, kSticks = 0.1f;
  const float up = (m_regionPush.speed ? (*m_regionPush.speed)[1] : 0) + gained[1] - weight;
  if (!IsSuffering() && up * kStep + m_drift[1] > (up <= kStanding ? kSticks : 0)) {
    StartInAir(Action::Fall, up);
  } else {
    velocity[1] = before;
    m_drift[1] = 0;
  }
}

void Vexx::Step(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls, float cameraYaw) {
  constexpr float kFastSpeed = 3;                 // above it he needs a moment to stop
  constexpr float kTurnAround = 135 * kRadians;
  constexpr float kLatestPress = 0.3f;            // fPLAYER_BUTTON_PRESS_DECAY_TIME: how long a pressed button waits
  constexpr float kLatestWallJump = kLatestPress; // also at ledges
  constexpr float kLateJumpTime = 0.1f;           // AttemptAirJump: after running off an edge, he can still jump
  const float turnStep = settings.turnSpeed * kRadians * kStep;
  // While he leaps along a wall, the stick is as he sees the wall, and not as the camera does.
  ReadStick(settings, controls, action == Action::ClimbLeap ? yaw : cameraYaw);
  m_drift = {};
  m_sincePush += kStep;
  m_actionTime += kStep;
  m_sinceLanding += kStep;
  m_grabDelay = std::max(m_grabDelay - kStep, 0.0f);
  m_climbDelay = std::max(m_climbDelay - kStep, 0.0f);
  m_barDelay = std::max(m_barDelay - kStep, 0.0f);
  m_poleDelay = std::max(m_poleDelay - kStep, 0.0f);
  m_attackDelay = std::max(m_attackDelay - kStep, 0.0f);
  m_unhurtable = std::max(m_unhurtable - kStep, 0.0f);
  m_sinceJumpPressed = controls.jump ? 0 : m_sinceJumpPressed + kStep;
  const bool pressesCrouch = controls.crouchHeld && !m_crouchHeld;
  m_crouchHeld = controls.crouchHeld;
  m_sinceCrouchPressed = pressesCrouch ? 0 : m_sinceCrouchPressed + kStep;
  m_sinceAttackPressed = controls.attack ? 0 : m_sinceAttackPressed + kStep;
  m_targetAge += kStep;
  m_attackPause = controls.attack ? 0 : m_attackPause + kStep;
  // The original gives them back on the ground, at a ledge, a climbing wall, a pole and in water. Not at the wall that he only holds for
  // a wall jump (GrabWall): one kick for each time in the air.
  if (onGround || IsHanging() || IsOnWall() || IsOnBar() || IsOnPole())
    m_mayKick = m_mayBlast = true;
  if (action == Action::Fly) {
    const Vector before = position;
    Fly(settings, controls, cameraYaw);
    return EndStep(before);
  }
  if (IsSwimming()) {
    const Vector before = position;
    Swim(settings, world, controls);
    return EndStep(before);
  }
  if (action == Action::Celebrate) {
    if (m_actionTime < kCelebrates)
      return;
    onGround = false; // the ground may have moved
    return Change(Action::Fall);
  }
  if (IsSuffering()) {
    const Vector before = position;
    m_wall.reset();
    Suffer(settings);
    if (!IsDying() && !IsDangling())
      FollowPush(settings, world);
    if (onGround && action != Action::KnockedBack && action != Action::Burn && action != Action::FallToDeath) {
      velocity[1] = 0;
      MoveOnGround(world, Way());
      if (m_sinceJumpPressed <= kLatestPress)
        JumpOutOfBlow(settings);
    } else if (m_sinceJumpPressed <= kLatestPress && JumpOutOfBlow(settings)) {
      MoveInAir(world, Way());
    } else {
      MoveInAir(world, Way());
      CountFall(!IsDying() && !IsDangling());
      if (onGround) {
        HurtByFall(settings, std::exchange(m_fallTime, 0.0f));
        velocity[1] = 0;
      }
      if (onGround && action == Action::KnockedBack)
        Change(health <= 0 ? Action::Die : Action::KnockedBackLand);
    }
    if (!IsDying() && world.FindWater(position))
      EnterWater(world, onGround);
    return EndStep(before);
  }
  if (pressesCrouch)
    PressCrouch(settings);
  if (!IsStone() && m_sinceCrouchPressed <= kLatestPress && StartGroundBlast(world))
    m_sinceCrouchPressed = 1000;
  if (m_sinceAttackPressed <= kLatestPress && PressAttack(settings))
    m_sinceAttackPressed = 1000;

  if (action == Action::LandHard || action == Action::LandSplat || action == Action::DiveLand || action == Action::Ignite) {
    if (m_sinceJumpPressed <= kLatestPress && JumpOutOfBlow(settings)) {
    } else if (m_actionTime >= ClipTime(settings, CurrentClip(settings))) {
      Change(onGround ? Action::Idle : Action::Fall);
    }
  } else if (IsSlashing()) { // only together with crouching, but out of the stabs always
    if ((m_crouchHeld || action == Action::Stab || action == Action::LastStab) && action != Action::Charge && action != Action::ChargeHold && CanStandUp(world))
      TryToJump(settings);
  } else if (action == Action::Uppercut || action == Action::Dive) {
    const bool isLate = action == Action::Dive || (velocity[1] < settings.uppercutCancelSpeed && m_actionTime > 0.5f);
    if (m_sinceJumpPressed <= kLatestPress && isLate) {
      StartInAir(Action::CancelJump, settings.cancelJumpSpeed);
      m_sinceJumpPressed = 1000;
    }
  } else if (action == Action::BurstLeap) {
    if (m_sinceJumpPressed <= kLatestPress) {
      StartInAir(Action::CancelJump, settings.cancelJumpSpeed);
      m_sinceJumpPressed = 1000;
    }
  } else if (IsAttackingInAir()) {
    // The jump button does nothing.
  } else if (IsCrouched()) {
    // The original jumps against a low ceiling, too. That could push him into it.
    if (CanStandUp(world))
      TryToJump(settings);
  } else if (action == Action::WallGrab) {
    if (m_sinceJumpPressed <= kLatestWallJump)
      StartJump(settings, Action::WallJump);
  } else if (IsHanging()) {
    if (m_sinceJumpPressed <= kLatestWallJump)
      PressJumpAtLedge(world, controls);
  } else if (IsOnPole()) {
    if (m_sinceJumpPressed <= kLatestWallJump)
      LeapFromPole(settings);
  } else if (onGround || (m_ranOffEdge && m_actionTime < kLateJumpTime)) {
    TryToJump(settings);
  }

  if (!m_carries)
    GrabPole(world);
  const float yawChange = m_isPushed ? ModAngle(m_wantedYaw - yaw) : 0;
  const auto groundDirection = [&] { return Direction(Cross(m_ground, {std::cos(yaw), 0, -std::sin(yaw)}), Forward()); };
  switch (action) {
  case Action::Idle: {
    TurnFeet();
    if (m_turn == Clip::TurnLowerKnee && m_actionTime >= ClipTime(settings, Clip::TurnLowerKnee))
      m_turn.reset();
    TurnTo(turnStep);
    const float left = m_isPushed ? std::fabs(ModAngle(m_wantedYaw - yaw)) : 0;
    Accelerate(settings, Direction(velocity, groundDirection()), 0);
    if (m_wantedSpeed > 0 && (m_actionTime >= 0.15f || left < 10 * kRadians))
      Change(Action::Move);
    else if (m_landedSoftly && m_actionTime >= settings.Get(Clip::LandLight).length)
      m_landedSoftly = false;
    if (action == Action::Idle)
      Twitch(settings);
    break;
  }
  case Action::Move:
    // JogAdvance and RunAdvance: only to one side, the left, and not from a walk. To the right, and slower, he turns in an arc.
    // From a jog he always skids, from a run only if he is fast.
    if (yawChange > kTurnAround && m_gaitSpeed >= settings.walkSpeed) {
      Change(m_gaitSpeed < settings.jogSpeed || HorizontalSpeed() > kFastSpeed ? Action::Skid : Action::Idle);
      break;
    }
    if (m_wantedSpeed == 0 && HorizontalSpeed() > kFastSpeed) {
      Change(Action::Skid);
      break;
    }
    TurnTo(turnStep);
    if (StandsOnSlide()) { // AccelerateToDesiredHorizontalVelocity: nothing helps him there
      constexpr float kSlower = 0.3f;
      velocity = groundDirection() * std::max(Length(velocity) - kSlower * settings.runSpeed / settings.slowDownTime * kStep, 0.0f);
      break;
    }
    Accelerate(settings, groundDirection(), m_wantedSpeed);
    m_gaitSpeed = m_wantedSpeed; // DetermineCurrentWalkMode
    if (m_wantedSpeed == 0)
      Change(Action::Idle);
    break;
  case Action::LookAround:
    Accelerate(settings, Direction(velocity, groundDirection()), 0);
    break;
  case Action::Push:
    Push(settings);
    break;
  case Action::CarryIdle:
  case Action::CarryWalk:
    TurnTo(turnStep);
    [[fallthrough]];
  case Action::Lift:
  case Action::Throw:
    Carry(settings, groundDirection());
    break;
  case Action::WallSneak:
  case Action::WallSneakLeft:
  case Action::WallSneakRight:
  case Action::WallPeekLeft:
  case Action::WallPeekRight:
    Sneak(settings, world);
    break;
  case Action::Skid:
    Accelerate(settings, groundDirection(), 0);
    if (Length(velocity) < 0.03f) {
      Change(m_wantedSpeed > 0 ? Action::Move : Action::Idle);
      if (action == Action::Idle)
        m_turn = Clip::TurnLowerKnee;
    } else if (!m_turn && Length(velocity) < kFastSpeed) {
      const float turn = m_isPushed ? ModAngle(m_wantedYaw - yaw) : 0;
      m_turn = std::fabs(turn) <= kPi / 2 ? Clip::TurnKneeUp : turn < 0 ? Clip::TurnRight : Clip::TurnLeft;
    }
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
  case Action::PoleLeap:
    // The height of the other jumps does not depend on the button.
    if (!controls.jumpHeld && m_actionTime > 0 && !m_isBounce)
      velocity[1] *= settings.releasedJump;
    [[fallthrough]];
  case Action::LongJump:
  case Action::HighJump:
  case Action::CarryJump:
  case Action::CarryFall:
  case Action::ThrowInAir:
  case Action::Fall:
  case Action::WallJump:
  case Action::WallJumpFall:
    if (action == Action::WallJump || action == Action::WallJumpFall)
      TurnInWallJump(settings, world);
    else
      ControlInAir(settings);
    velocity[1] -= Weight(settings, world);
    CountFall();
    // JumpAdvance: at the top of a jump he also reaches for what is ahead and above.
    if (action == Action::ThrowInAir && m_actionTime >= ClipTime(settings, Clip::ThrowInAir))
      Change(Action::Fall);
    if (m_carries || action == Action::ThrowInAir) {
      if (velocity[1] <= 0 && !IsFalling())
        Change(Action::CarryFall);
      break;
    }
    if (velocity[1] <= 0 && StartGliding(settings, world))
      break;
    if (velocity[1] <= 0 && !IsFalling() && !GrabAhead(world))
      Change(action == Action::WallJump ? Action::WallJumpFall : Action::Fall);
    break;
  case Action::WallGrab: // WallGrabAdvance: nothing pulls him down while he holds on
    if (m_actionTime >= settings.wallGrabTime)
      Change(Action::Fall);
    break;
  case Action::LedgeHang:
  case Action::ShimmyLeft:
  case Action::ShimmyRight:
    Hang(settings, world, controls);
    break;
  case Action::PullUp:
    PullUp(settings, world);
    break;
  case Action::Slide:
    Slide(settings);
    break;
  case Action::ClimbIdle:
  case Action::ClimbUp:
  case Action::ClimbLeft:
  case Action::ClimbRight:
    Climb(settings, world, controls);
    break;
  case Action::ClimbSlide:
    SlideDownWall(world, controls);
    break;
  case Action::ClimbLeapStart:
  case Action::ClimbLeap:
    LeapAlongWall(settings, world, controls);
    break;
  case Action::ClimbCatch:
    CatchWall(settings, world, controls);
    break;
  case Action::BarMove:
  case Action::BarHangLeft:
  case Action::BarHangRight:
    HangOnBar(settings, world, controls);
    break;
  case Action::PoleIdle:
  case Action::PoleClimb:
  case Action::PoleSlide:
  case Action::PoleOnto:
  case Action::PoleSit:
    HoldPole(settings, world, controls);
    break;
  case Action::LandHard:
  case Action::LandSplat:
  case Action::DiveLand:
    velocity = {};
    break;
  case Action::Ignite:
    velocity = {0, onGround ? 0 : velocity[1] - Weight(settings, world), 0};
    break;
  case Action::Slash1:
  case Action::Slash2:
  case Action::Slash3:
  case Action::Charge:
  case Action::ChargeHold:
  case Action::Smash:
  case Action::ChargedSmash:
  case Action::Launch:
  case Action::ThrowFire:
    Slash(settings, world, controls.attackHeld);
    break;
  case Action::Stab:
  case Action::LastStab:
    Stab(settings);
    break;
  case Action::Uppercut:
  case Action::FlareKick:
  case Action::ThrowFireInAir:
  case Action::GroundBlast:
  case Action::CancelJump:
  case Action::Dive:
    AttackInAir(settings);
    break;
  case Action::Glide:
  case Action::GlideDive:
  case Action::GlideBrake:
    Glide(settings, world, controls);
    break;
  case Action::BurstLeap:
    AdvanceBurstLeap(settings, world);
    break;
  default: // Swim does the rest.
    break;
  }

  const bool holdsOn = IsHanging() || IsOnWall() || IsOnBar() || IsOnPole() || action == Action::WallGrab || action == Action::PullUp;
  if (!holdsOn)
    FollowPush(settings, world);

  // What holds on to something has already moved.
  const Vector before = position;
  m_wall.reset();
  if (IsGliding()) {
    const Vector flight = velocity;
    MoveInAir(world, Way());
    if (onGround) {
      LosePower();
    } else if (GrabLedgeNear(world, before)) { // GrabLedge asks for no mode
    } else if (m_wall && Dot(Forward(), m_wall->normal) <= 0) { // HandleWallCollision: the glide has no flag to take a net or bars
      LosePower();
      yaw = ModAngle(yaw + kPi);
      constexpr float kBack = 5;
      velocity = Direction(flight, {}) * -kBack;
      velocity[1] = 0;
      Change(Action::CancelJump);
    }
  } else if (IsJumping() || IsFalling()) {
    const float upSpeed = velocity[1];
    MoveInAir(world, Way());
    // Stuck between steep surfaces: the game lets him stand there.
    constexpr float kStuckTime = 0.5f;
    if (IsFalling() && !onGround && m_sincePush >= kStuckTime && m_actionTime >= kStuckTime && position[1] - before[1] >= -0.001f * kStep) {
      onGround = m_isStuck = true;
      m_ground = {0, 1, 0};
      m_isSlippery = false;
      m_friction = 1;
      m_fallTime = 0;
    }
    if (onGround)
      Land(settings);
    else if (!m_carries && action != Action::ThrowInAir)
      TryToGrab(settings, world, before, upSpeed);
  } else if (action == Action::BurstLeap) {
    MoveInAir(world, Way());
    if (onGround)
      Land(settings);
  } else if (action == Action::ClimbSlide || (action == Action::Ignite && !onGround)) {
    MoveInAir(world, Way());
  } else if (IsAttackingInAir()) {
    // While he bends his knees for the uppercut, he stays where he stands.
    if (action != Action::Uppercut || velocity[1] > 0 || !onGround) {
      MoveInAir(world, Way());
    } else if (m_dash) {
      const Vector speed = velocity;
      MoveOnGround(world, Way());
      velocity = speed;
    }
    // The kick goes on to its end, also on the ground.
    if (onGround && action != Action::FlareKick && action != Action::ThrowFireInAir && action != Action::Uppercut)
      Land(settings);
    else if (!onGround && action == Action::CancelJump)
      GrabLedgeNear(world, before);
  } else if (!holdsOn) {
    if (Length(velocity) > 0.001f)
      m_isStuck = false;
    const Vector speed = velocity;
    MoveOnGround(world, Way());
    if (onGround && RunsIntoWall(settings, world, speed)) {
      velocity = Forward() * -settings.knockbackSpeed;
      Change(Action::WallKnockback);
      return EndStep(before);
    }
    if (onGround && (StartPushing(settings) || StartSneaking(world)))
      return EndStep(before);
    // Where only a part of his feet has something below it, he slips off.
    constexpr float kSlip = 0.02f, kHold = 0.025f;
    if (onGround && (action == Action::Idle || action == Action::Crouch) && Length(m_edge) * kRadius > kHold) {
      const Vector slip = Direction(m_edge, {}) * kSlip;
      if (!FindBodyHit(world, position, slip))
        position = position + slip;
    }
    // He can run up a slide for a moment.
    constexpr float kRunsUp = 2;
    const bool runsUp = action == Action::Move && Length(velocity) > kRunsUp && Dot(Forward(), m_ground) < 0;
    if (!onGround && action != Action::Slide)
      Change(m_carries ? Action::CarryFall : Action::Fall);
    else if (action == Action::Slide)
      AdvanceSlideExit();
    else if (StandsOnSlide() && !runsUp)
      StartSlide(settings);
  }

  if (m_pushTime > 0 && !IsHanging() && !IsOnWall() && !IsOnBar() && !IsOnPole() && action != Action::PullUp) {
    // ManageVelocityOverride
    m_pushTime -= kStep;
    if (m_pushTime <= 0 && m_pushSlows > 0)
      m_push = {};
    else if (const float speed = Length(m_push); speed > 0)
      m_push = m_push * (std::max(speed - m_pushSlows * kStep, 0.0f) / speed);
    if (onGround) {
      const Vector own = velocity;
      MoveOnGround(world, m_push * kStep);
      velocity = own;
    } else if (!FindBodyHit(world, position, m_push * kStep))
      position = position + m_push * kStep;
  }

  // JumpAdvance: he has just jumped out of the water.
  constexpr float kLeavesTime = 0.25f;
  if (!(IsJumping() && m_actionTime <= kLeavesTime && velocity[1] > 0) && action != Action::BurstLeap && world.FindWater(position))
    EnterWater(world, onGround);
  EndStep(before);
}

void Vexx::EndStep(const Vector& before) {
  ClampSpeed(), DropWhenBusy();
  m_stepsWithoutWall = m_wall ? 0 : m_stepsWithoutWall + 1;
  m_realVelocity = (position - before) * (1 / kStep);
  m_speeds[m_nextSpeed] = m_wantedSpeed; // UpdateWalkAnimPair: what the stick asks for. On ice his legs run before he gets on.
  m_nextSpeed = (m_nextSpeed + 1) % m_speeds.size();
  averageSpeed = 0;
  for (const float speed : m_speeds)
    averageSpeed += speed / static_cast<float>(m_speeds.size());
}

Clip Vexx::CurrentClip(const VexxSettings& settings) const {
  switch (action) {
  case Action::Idle:
    if (m_balance)
      return *m_balance;
    if (m_turn)
      return *m_turn;
    return m_landedSoftly ? Clip::LandLight : m_twitch.value_or(Clip::Idle);
  case Action::Move:
    return IsStone() && m_wantedSpeed > settings.runSpeed ? Clip::StoneRun : Clip::Run;
  case Action::Skid:
    return m_turn.value_or(Clip::Skid);
  case Action::Crouch:
    return Clip::Crouch;
  case Action::CrouchedSkid:
    return m_crouchHeld && Length(velocity) < 2 ? Clip::Crouch : Clip::CrouchedSkid;
  case Action::HighJump:
    return Clip::HighJump;
  case Action::WallGrab:
    return Clip::WallGrab;
  case Action::LedgeHang:
    return m_actionTime < settings.Get(Clip::LedgeCatch).length ? Clip::LedgeCatch : Clip::LedgeHang;
  case Action::ShimmyLeft:
    return Clip::ShimmyLeft;
  case Action::ShimmyRight:
    return Clip::ShimmyRight;
  case Action::PullUp:
    return Clip::PullUp;
  case Action::Jump:
  case Action::DoubleJump:
  case Action::LongJump:
  case Action::WallJump:
  case Action::PoleLeap:
    if (velocity[1] < settings.slowingSpeed)
      return Clip::JumpSlowing;
    return action == Action::Jump || action == Action::PoleLeap ? Clip::Jump
           : action == Action::DoubleJump ? Clip::DoubleJump
           : action == Action::LongJump   ? Clip::LongJump
                                          : Clip::WallJump;
  case Action::Fall:
  case Action::FallToDeath:
  case Action::WallJumpFall:
    return m_fallTime >= settings.panicTime && velocity[1] < -10 ? Clip::Panic : Clip::Fall;
  case Action::Fly:
    return Clip::Glide;
  case Action::LandHard:
    return Clip::LandHard;
  case Action::LandSplat:
    return Clip::LandSplat;
  case Action::Slide:
    return m_slidesBackwards || std::fabs(m_side) <= 0.01f ? Clip::Slide : m_side > 0 ? Clip::SlideLeanRight : Clip::SlideLeanLeft;
  case Action::ClimbIdle:
    return Clip::ClimbIdle;
  case Action::ClimbUp:
    return Clip::ClimbUp;
  case Action::ClimbLeft:
    return Clip::ClimbLeft;
  case Action::ClimbRight:
    return Clip::ClimbRight;
  case Action::ClimbSlide:
    return Clip::ClimbSlide;
  case Action::ClimbLeapStart:
    return m_leapSide < 0 ? Clip::LeapLeftStart : m_leapSide > 0 ? Clip::LeapRightStart : Clip::LeapUpStart;
  case Action::ClimbLeap:
    return m_leapSide < 0 ? Clip::LeapLeft : m_leapSide > 0 ? Clip::LeapRight : Clip::LeapUp;
  case Action::ClimbCatch:
    return m_leapSide < 0 ? Clip::LeapLeftCatch : m_leapSide > 0 ? Clip::LeapRightCatch : Clip::LeapUpCatch;
  case Action::BarMove:
    return Clip::BarMove;
  case Action::BarHangLeft:
    return Clip::BarHangLeft;
  case Action::BarHangRight:
    return Clip::BarHangRight;
  case Action::PoleIdle:
    return m_poleLeft ? Clip::PoleIdleLeft : Clip::PoleIdleRight;
  case Action::PoleClimb:
    return Clip::PoleClimb;
  case Action::PoleSlide:
    return m_poleLeft ? Clip::PoleDownLeft : Clip::PoleDownRight;
  case Action::PoleOnto:
    return Clip::PoleOnto;
  case Action::Slash1:
    return Clip::Slash1;
  case Action::Slash2:
    return Clip::Slash2;
  case Action::Slash3:
    return Clip::Slash3;
  case Action::Charge:
    return Clip::Charge;
  case Action::ChargeHold:
    return Clip::ChargeHold;
  case Action::Smash:
    return Clip::Smash;
  case Action::ChargedSmash:
    return Clip::ChargedSmash;
  case Action::Launch:
    return Clip::Launch;
  case Action::Stab:
    return m_stabs % 2 == 1 ? Clip::StabLeft : Clip::StabRight;
  case Action::LastStab:
    return Clip::LastStab;
  case Action::ThrowFire:
    return Clip::ThrowFire;
  case Action::ThrowFireInAir:
    return Clip::ThrowFireInAir;
  case Action::Ignite:
    return Clip::Ignite;
  case Action::Uppercut:
    return Clip::Uppercut;
  case Action::FlareKick:
    return Clip::FlareKick;
  case Action::GroundBlast:
    return Clip::GroundBlast;
  case Action::CancelJump:
    return Clip::CancelJump;
  case Action::Dive:
    return Clip::Dive;
  case Action::DiveLand:
    return Clip::DiveLand;
  case Action::SurfaceIdle: // while he turns, he moves his arms
    return m_isPushed && std::fabs(ModAngle(m_wantedYaw - yaw)) > 0.01f ? Clip::SurfaceSwim : Clip::SurfaceIdle;
  case Action::SurfaceSwim:
    return Clip::SurfaceSwim;
  case Action::WaterIdle:
    return Clip::WaterIdle;
  case Action::WaterSwim:
    return Clip::WaterSwim;
  case Action::WaterSwimUp:
    return Clip::WaterSwimUp;
  case Action::WaterSwimDown:
    return Clip::WaterSwimDown;
  case Action::LeapToShore:
    return Clip::LeapToShore;
  case Action::Drown:
    return Clip::Drown;
  case Action::Flinch:
    return Clip::Flinch;
  case Action::FlinchBackwards:
    return Clip::FlinchBackwards;
  case Action::KnockedBack:
    return Clip::KnockedBack;
  case Action::KnockedBackLand:
    return Clip::KnockedBackLand;
  case Action::GetUp:
    return Clip::GetUp;
  case Action::Dangle:
    return Clip::Dangle;
  case Action::PickedUp:
    return Clip::PickedUp;
  case Action::Punched:
    return Clip::Punched;
  case Action::Shocked:
    return Clip::Shocked;
  case Action::Struggle:
    return Clip::Struggle;
  case Action::BreakFree:
    return Clip::BreakFree;
  case Action::Burn:
    return Clip::Burn;
  case Action::FakeRun:
    return Clip::FakeRun;
  case Action::OpenDoors:
    return Clip::OpenDoors;
  case Action::GateBlast:
    return Clip::GateBlast;
  case Action::Finale:
    return Clip::Finale;
  case Action::SceneCrouch:
    return Clip::SceneCrouch;
  case Action::GetGlide:
    return Clip::GetGlide;
  case Action::GetStone:
    return Clip::GetStone;
  case Action::GetSwim:
    return Clip::GetSwim;
  case Action::Glide:
    return Clip::Glide;
  case Action::BurstLeap:
    return Clip::BurstLeap;
  case Action::GlideDive:
    return Clip::GlideDive;
  case Action::GlideBrake:
    return Clip::GlideBrake;
  case Action::Die:
    return Clip::Die;
  case Action::LookAround:
    return m_turnsWhileLooking ? Clip::LookTurn : Clip::LookOver;
  case Action::Push:
    return Clip::Push;
  case Action::Lift:
    return Clip::Lift;
  case Action::CarryIdle:
    return Clip::CarryIdle;
  case Action::CarryWalk:
    return Clip::CarryWalk;
  case Action::CarryJump:
    return Clip::CarryJump;
  case Action::CarryFall:
    return Clip::CarryFall;
  case Action::Throw:
    return Clip::Throw;
  case Action::ThrowInAir:
    return Clip::ThrowInAir;
  case Action::WallSneak:
    return Clip::WallSneak;
  case Action::WallSneakLeft:
    return Clip::WallSneakLeft;
  case Action::WallSneakRight:
    return Clip::WallSneakRight;
  case Action::WallPeekLeft:
    return Clip::WallPeekLeft;
  case Action::WallPeekRight:
    return Clip::WallPeekRight;
  case Action::DieSquashed:
    return Clip::DieSquashed;
  case Action::DieLava:
    return Clip::DieLava;
  case Action::DieQuicksand:
    return Clip::DieQuicksand;
  case Action::DieInAir:
    return onGround ? Clip::LandDead : Clip::DieInAir;
  case Action::WallKnockback:
    return Clip::WallKnockback;
  case Action::Celebrate:
    return Clip::Celebrate;
  case Action::PoleSit:
    return m_landsOnPole ? Clip::PoleLand : Clip::PoleSit;
  }
  return Clip::Idle;
}

// CPlayerObject::GetInformationAboutSoundToBePlayed. While he only hangs on a ledge, it is still the ground.
std::uint32_t Vexx::TouchedTypes() const {
  if (action == Action::PullUp)
    return m_hands.Types();
  if (action == Action::WallGrab || action == Action::WallJump)
    return m_wallTypes;
  if (IsOnBar())
    return m_barTypes;
  if (action == Action::PoleClimb || action == Action::PoleSlide || action == Action::PoleOnto || action == Action::PoleSit)
    return m_pole.types;
  const bool isOnWall = IsOnWall() && action != Action::ClimbLeapStart;
  return isOnWall ? m_wallHands.Get(WallHands::kLeft).types : groundTypes;
}

} // namespace vexxed
