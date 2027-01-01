// The powers that Vexx gets at some places for a short time: he is made of stone, has wings, or swims like a fish. They follow
// GetPowerupSetup, LosePowerupAdvance, GivePowerup and LoseCurrentPowerup in PlayerObject.cpp of Vexx Decompiled, and the
// functions named below. See docs/notes/powers.md.
#include "vexx.hpp"

#include "files/links.hpp"
#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

void Vexx::ChangePower(std::string_view mode) {
  if (IsDying() || action == Action::Celebrate)
    return;
  const bool isGlide = SameName(mode, "get_glide_powerup"), isStone = SameName(mode, "get_stone_powerup");
  if (isGlide || isStone || SameName(mode, "get_swim_powerup")) {
    LosePower();
    m_wall.reset();
    velocity = {};
    lean = bank = bob = 0;
    return Change(isGlide ? Action::GetGlide : isStone ? Action::GetStone : Action::GetSwim);
  }
  if (SameName(mode, "lose_powerup"))
    return LosePower();
  if (IsGettingPower() && (SameName(mode, "idle") || SameName(mode, "fall")))
    Change(onGround && SameName(mode, "idle") ? Action::Idle : Action::Fall);
}

void Vexx::LosePower() {
  if (IsGettingPower())
    Change(Action::Fall);
  const Power before = power;
  power = Power::None;
  if (before == Power::Glide)
    m_lostGlide = true;
  if (before == Power::None || IsDying() || IsSuffering() || IsSwimming())
    return;
  lean = bank = 0;
  Change(onGround ? Action::Idle : Action::Fall);
}

// SlopeSlideAdvance: keeps sliding for a brief grace window off a slippery slope, then falls or exits to run/idle.
void Vexx::AdvanceSlideExit() {
  constexpr float kMinGrace = 0.3f, kAirFallTime = 1.2f, kRunSpeed = 2.0f;
  if (onGround && StandsOnSlide()) {
    m_slideOffTime = m_slideOffLimit = m_slideAirTime = 0;
    return;
  }
  if (m_slideOffTime == 0)
    m_slideOffLimit = std::max(Length(velocity) * 0.7f / 50.0f, kMinGrace);
  m_slideOffTime += kStep;
  m_slideAirTime = onGround ? 0 : m_slideAirTime + kStep;
  if (m_slideOffTime < m_slideOffLimit)
    return;
  if (!onGround) {
    if (m_slideAirTime > kAirFallTime)
      Change(Action::Fall);
  } else {
    // Mode 89, SKID_LEFT_FACING: he skids low until he has stopped, and has no control. It shares SkidAdvance and the jump with the
    // crouched skid, which stands in for it here, with the animation of its own.
    Change(Length(velocity) > kRunSpeed ? Action::CrouchedSkid : Action::Idle);
    m_skidsOutOfSlide = action == Action::CrouchedSkid;
  }
}

// CBasicPhysics::CorrectSpeed with the limit that CPlayerObject::Setup gives him. The 100 m/s of other things is only the default.
void Vexx::ClampSpeed() {
  if (const float speed = Length(velocity); speed > maxSpeed)
    velocity = velocity * (maxSpeed / speed);
}

// ShouldBeginGliding and GlideSetup
bool Vexx::StartGliding(const VexxSettings& settings, const SolidWorld& world) {
  if (power != Power::Glide || world.FindHit(position, {0, -settings.glideClearance, 0}, 0))
    return false;
  BeginGliding();
  return true;
}

void Vexx::BeginGliding() {
  m_glideSpeed = HorizontalSpeed();
  Change(Action::Glide);
  lean = bank = 0;
  m_fallTime = 0;
}

// GlideAdvance: as in an airplane, forward is down and makes him faster, and backward is up and makes him slower.
void Vexx::Glide(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kPitchBlend = 0.05f, kBankBlend = 0.05f, kMostBank = 50 * kRadians, kUsualSpeed = 10;
  const float steepest = settings.glideSteepest * kRadians;
  const float forward = std::clamp(controls.forward, -1.0f, 1.0f), right = std::clamp(controls.right, -1.0f, 1.0f);
  lean += ModAngle(-forward * steepest - lean) * kPitchBlend;
  // CalculateGlidingVelocity
  if (forward != 0)
    m_glideSpeed += forward * settings.glideSpeedUp * kStep;
  else if (m_glideSpeed < kUsualSpeed)
    m_glideSpeed = std::min(m_glideSpeed + kStep, kUsualSpeed);
  m_glideSpeed = std::clamp(m_glideSpeed, 0.0f, settings.glideSpeed);
  const float before = velocity[1];
  velocity = Ahead() * m_glideSpeed;
  if (lean <= 0)
    velocity[1] = std::min(settings.glideFallSpeed, velocity[1]);
  else if (m_glideSpeed <= 0)
    velocity[1] = std::max(before, settings.glideFallSpeed);
  velocity[1] -= Weight(settings, world) / 2;
  // CalculateGlidingTurning
  yaw = ModAngle(yaw - right * settings.glideTurnSpeed * kRadians * kStep);
  const float most = kMostBank * (1 - std::max(lean, 0.0f) / steepest);
  bank += ((right == 0 ? 0 : std::copysign(most, -right)) - bank) * kBankBlend;
  const Action next = lean < -steepest / 2 ? Action::GlideDive : lean > steepest / 2 ? Action::GlideBrake : Action::Glide;
  if (next != action)
    Change(next);
}

// WaterBurstLeapSetup: the faster he swims, the higher he shoots out of the water.
void Vexx::StartBurstLeap(const VexxSettings& settings) {
  constexpr float kLeast = 0.5f;
  if (lean > settings.burstSteepest * kRadians)
    velocity = {};
  StartInAir(Action::BurstLeap, settings.burstSpeed * std::max(m_swimForce / settings.suitForce, kLeast));
  bank = bob = 0;
}

// WaterBurstLeapAdvance: at the top it becomes a dive.
void Vexx::AdvanceBurstLeap(const VexxSettings& settings, const SolidWorld& world) {
  constexpr float kLocked = 0.25f; // seconds, LockAirControl
  if (m_actionTime > kLocked)
    ControlInAir(settings);
  velocity[1] -= Weight(settings, world);
  if (velocity[1] <= 0)
    Change(Action::Dive);
}

// SetModeData, and CRegion::ApplyTo for the water, which carries a part of him
float Vexx::Weight(const VexxSettings& settings, const SolidWorld& world) const {
  const float usual = kGravity * settings.gravity * kStep;
  if (!IsStone())
    return usual;
  return usual * settings.stoneGravity * (world.FindWater(position) ? 1 - 1 / settings.stoneDensity : 1);
}

// CRegion::ApplyTo, and UpdateBasicPhysics in Actor.cpp
void Vexx::FollowPush(const VexxSettings& settings, const SolidWorld& world) {
  // CRegion::ApplyTo: the drag of a region slows him, the more the faster he is, before the region pushes him. That of water is in
  // UpdateSwimming.
  if (const float speed = Length(velocity); m_regionPush.drag > 0 && speed >= 0.01f) {
    const float slowing = settings.waterArea * m_regionPush.drag * 10 * speed * speed / settings.mass;
    velocity = velocity * (1 - std::clamp(slowing * kStep / speed, 0.0f, 1.0f));
  }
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

} // namespace vexxed
