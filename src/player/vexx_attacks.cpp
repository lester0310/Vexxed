// The attacks of Vexx. They follow AttemptToHandleActionButtonPress, AttemptToHandleUppercut,
// AttemptToHandleCrouchButtonPress and the functions named below, all in PlayerObject.cpp of Vexx Decompiled. They only
// move him: whom he hits is in src/creatures.
#include "vexx.hpp"

#include "player/vexx_body.hpp"
#include "player/vexx_modes.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

bool Vexx::IsSlashing() const {
  return action == Action::Slash1 || action == Action::Slash2 || action == Action::Slash3 || action == Action::Charge ||
         action == Action::ChargeHold || action == Action::Smash || action == Action::ChargedSmash || action == Action::Launch || action == Action::Stab ||
         action == Action::LastStab || action == Action::ThrowFire;
}

bool Vexx::IsAttackingInAir() const {
  return action == Action::Uppercut || action == Action::FlareKick || action == Action::ThrowFireInAir || action == Action::GroundBlast ||
         action == Action::CancelJump ||
         action == Action::Dive;
}

float Vexx::ClipTime(const VexxSettings& settings, Clip clip) {
  const auto& animation = settings.Get(clip);
  return animation.length / animation.speed;
}

// CSkeletonStream::UpdateTime: an animation that plays once stops one of its pictures before the last.
float Vexx::ClipEnd(const VexxSettings& settings, Clip clip) {
  constexpr float kPicture = 1.0f / 30;
  const auto& animation = settings.Get(clip);
  return std::max(animation.length - kPicture, 0.0f) / animation.speed;
}

// How fast an animation moves him in this step. It has moved on when it does, so this is the way until the end of the step.
float Vexx::ClipSpeed(const VexxSettings& settings, Clip clip, const std::vector<float>& way) const {
  const float time = ClipTime(settings, clip), end = ClipEnd(settings, clip);
  return (At(way, std::min(m_actionTime + kStep, end) / time) - At(way, std::min(m_actionTime, end) / time)) / kStep;
}

// ActivateAutoTargetSystem, after each attack
void Vexx::FindTarget() {
  constexpr float kFar = 5, kAside = kPi / 3;
  m_toTarget.reset();
  m_targetAge = 0;
  float nearest = kFar;
  for (const Vector& place : m_targets) {
    const Vector way = place - position;
    const float distance = Length(way), angle = ModAngle(std::atan2(-way[0], -way[2]) - yaw);
    if (distance < nearest && std::fabs(angle) < kAside) {
      nearest = distance;
      m_toTarget = angle;
    }
  }
}

// PunchAttackSetup: before each slash he turns to his target. Without one the player can turn him, but not all the way around.
void Vexx::StartSlash(const VexxSettings& settings, Action slash) {
  constexpr float kForgets = 1.5f;
  Change(slash);
  if (m_toTarget && m_targetAge <= kForgets)
    yaw = ModAngle(yaw + *m_toTarget);
  else
    TurnTo(settings.slashTurn * kRadians);
  m_turnLeft = 0;
}

// Returns false if the button does nothing at this moment. Then it is tried again for a short time.
bool Vexx::PressAttack(const VexxSettings& settings) {
  if (m_carries || action == Action::Throw || action == Action::ThrowInAir)
    return PressThrow();
  // AttemptToHandleActionButtonPress: as stone he has no attack but the dive, after a long fall.
  const bool falls = action == Action::Jump || action == Action::DoubleJump || action == Action::Fall || action == Action::WallJump ||
                     action == Action::WallJumpFall || action == Action::ClimbLeap;
  if (IsStone() && !(falls && m_fallTime >= settings.diveTime))
    return false;
  constexpr float kHighJumpTime = 0.15f; // before he can kick out of a high jump
  const auto kick = [&] {
    if (m_attackDelay > 0) // after he let go of a wall with this button, or began a leap along it
      return false;
    if (m_fallTime >= settings.diveTime) {
      Change(Action::Dive);
      return true;
    }
    if (!m_mayKick || IsStone())
      return false;
    constexpr float kThrowSpeed = 10;
    if (m_isBurning && action != Action::HighJump)
      StartInAir(Action::ThrowFireInAir, kThrowSpeed);
    else
      StartInAir(Action::FlareKick, settings.kickSpeed);
    m_mayKick = false;
    return true;
  };
  switch (action) {
  case Action::WallSneak:
  case Action::WallSneakLeft:
  case Action::WallSneakRight:
  case Action::WallPeekLeft:
  case Action::WallPeekRight:
  case Action::Idle:
  case Action::Move:
  case Action::Skid: // mode 224, SKID_TO_STOP
    StartSlash(settings, m_isBurning ? Action::ThrowFire : Action::Slash1);
    return true;
  case Action::Crouch:
    StartUppercut();
    return true;
  case Action::CrouchedSkid:
    StartDash();
    return true;
  case Action::Stab:
  case Action::LastStab:
    if (m_crouchHeld && std::fabs(ModAngle(m_wantedYaw - yaw)) < kPi / 3)
      StartDash();
    else if (m_crouchHeld)
      StartUppercut();
    return m_crouchHeld;
  case Action::Slash1:
  case Action::Slash2:
    if (StartStabs(settings))
      return true;
    if (m_actionTime <= (action == Action::Slash1 ? settings.slash1Time : settings.slash2Time))
      return false;
    if (m_crouchHeld)
      StartUppercut();
    else
      StartSlash(settings, action == Action::Slash1                       ? Action::Slash2
                           : m_actionTime < settings.slash3Window ? Action::Slash3
                                                                  : Action::Charge);
    return true;
  case Action::Slash3:
    if (m_actionTime <= settings.slash3Time)
      return false;
    StartSlash(settings, Action::Slash1);
    return true;
  case Action::Smash:
  case Action::ChargedSmash:
    if (m_actionTime <= settings.smashTime)
      return false;
    if (action == Action::Smash)
      StartSlash(settings, Action::Launch);
    else
      StartUppercut();
    return true;
  case Action::HighJump:
    return m_actionTime > kHighJumpTime && kick();
  case Action::LedgeHang:
  case Action::ShimmyLeft:
  case Action::ShimmyRight: { // LedgeHangLetGoAndFall
    constexpr float kHangTime = 0.75f, kDropBack = 0.3f, kDropSpeed = 0.1f, kDropDelay = 0.5f;
    if (m_actionTime <= kHangTime)
      return false;
    position = position + Forward() * -kDropBack;
    LetGo(kDropSpeed, 0);
    m_grabDelay = kDropDelay;
    return true;
  }
  case Action::ClimbIdle:
  case Action::ClimbUp:
  case Action::ClimbLeft:
  case Action::ClimbRight:
  case Action::ClimbSlide:
  case Action::ClimbCatch:
  case Action::BarMove:
  case Action::BarHangLeft:
  case Action::BarHangRight: { // CheckForDropFromWall
    constexpr float kFirstTime = 0.25f, kBack = 3;
    if ((action == Action::ClimbUp || action == Action::ClimbLeft || action == Action::ClimbRight) && m_actionTime < kFirstTime)
      return false;
    LetGo(kBack, 0);
    m_fallTime = 0;
    m_attackDelay = settings.dropAttackDelay;
    return true;
  }
  case Action::PoleSit: // from its top down to its side
    position = position + Turned({0, -1.75f, 0.25f}, yaw);
    HoldPoleSide();
    return true;
  case Action::Jump:
  case Action::DoubleJump:
  case Action::Fall:
  case Action::WallJump:
  case Action::WallJumpFall:
  case Action::ClimbLeap:
  case Action::BurstLeap:
  case Action::Glide:
  case Action::GlideDive:
  case Action::GlideBrake:
    return kick();
  case Action::Dive:
    if (!m_mayKick)
      return false;
    m_fallTime = 0;
    return kick();
  default:
    return false;
  }
}

// He has struck an enemy with the first slash, and the player has pressed again before the second one can follow. The enemy hears of the
// blow a frame later than in the original.
bool Vexx::StartStabs(const VexxSettings& settings) {
  constexpr float kNear = 1.75f, kAhead = 1.3089969f, kLater = 0.034f; // the angle is 75 degrees
  if (action != Action::Slash1 || !m_struck || m_actionTime > settings.slash1Time + kLater)
    return false;
  const Vector way = *m_struck - position;
  if (Length(way) >= kNear || std::fabs(ModAngle(std::atan2(-way[0], -way[2]) - yaw)) >= kAhead)
    return false;
  Change(Action::Stab);
  m_stabs = 1;
  m_stabTime = 0;
  m_endsStabs = false;
  return true;
}

// How much an animation that carries him does so at this time after it began. The original blends from the pose that he had into
// the animation, and moves him by what the blended body does: so he begins slowly, as slowly as his files say for the two modes.
float Vexx::CarriedPart(const VexxSettings& settings, float time) const {
  return settings.transitions.Between(ModeName(m_cameFrom), ModeName(action)).Amount(time);
}

// Forward along the ground: where his own speed goes in a slash
Vector Vexx::SlashWay() const { return Direction(Cross(m_ground, {std::cos(yaw), 0, -std::sin(yaw)}), Forward()); }

// His speed as the original keeps it, and as links read and change it. In a slash that is only what is left of his run: the animation
// moves him on top of it, and is no part of it (CMachinePartFormula::ChannelValue reads the velocity of the physics).
Vector Vexx::LinkSpeed() const { return IsSlashing() ? SlashWay() * m_slashSpeed : velocity; }

void Vexx::SetLinkSpeed(const Vector& speed) {
  if (IsSlashing())
    m_slashSpeed = std::max(Dot(speed, SlashWay()), 0.0f);
  else
    velocity = speed;
}

// FuryAttackAdvance, and PunchAttackAdvance for the last one
void Vexx::Stab(const VexxSettings& settings) {
  constexpr float kGrip = 0.25f, kLunge = 15, kLungeTime = 0.1f;
  m_slashSpeed = std::max(m_slashSpeed - kGrip * settings.runSpeed / settings.slowDownTime * kStep, 0.0f);
  const float length = ClipEnd(settings, CurrentClip(settings));
  if (action == Action::LastStab) {
    if (m_actionTime >= length)
      return Change(Action::Idle);
  } else {
    m_endsStabs = m_endsStabs || m_attackPause > settings.stabTimeout || m_stabs >= settings.mostStabs;
    m_stabTime += kStep;
    if (m_stabTime >= length + settings.stabHold) {
      if (m_endsStabs)
        return Change(Action::LastStab);
      ++m_stabs;
      m_stabTime = 0;
    }
  }
  // SetVelocityOverride(forward * 15, 0.1, 1): on top of his own speed, and it gets evenly slower until the time is over.
  const bool lunges = action == Action::Stab && m_stabs > 1 && m_stabTime < kLungeTime;
  const float lunge = lunges ? kLunge * std::max(1 - (m_stabTime + kStep) / kLungeTime, 0.0f) : 0;
  velocity = SlashWay() * (m_slashSpeed + lunge);
}

// AttemptToHandleMightyGauntlets. The original can do it wherever he is, also on a wall or a pole. That was not tried.
bool Vexx::Ignite() {
  if (action == Action::Ignite || action == Action::Celebrate || IsSuffering() || IsSwimming() || IsStone() || IsGettingPower() || power == Power::Glide)
    return false;
  velocity = {};
  lean = bank = 0;
  Change(Action::Ignite);
  return true;
}

void Vexx::StartInAir(Action next, float upSpeed) {
  Change(next);
  if (next == Action::FlareKick || next == Action::ThrowFireInAir) // FlareKickSetup: velocity = (0, speed, 0)
    velocity = {};
  velocity[1] = upSpeed;
  onGround = false;
  m_isStuck = false;
  m_fallTime = 0;
}

// DashUppercutSetup
void Vexx::StartDash() {
  if (!m_isPushed)
    return StartUppercut();
  Change(Action::Uppercut);
  m_dash = HorizontalSpeed();
  velocity[1] = 0;
}

// UppercutSetup
void Vexx::StartUppercut() {
  m_dash.reset();
  TurnTo(kPi);
  Change(Action::Uppercut);
  velocity = {};
}

// AttemptToHandleCrouchButtonPress and CanGroundBlast: only if nothing is right below him. Once in each jump
bool Vexx::StartGroundBlast(const SolidWorld& world) {
  constexpr float kClear = 0.4f, kLongJumpTime = 0.3f, kKickTime = 0.35f;
  const bool fits = action == Action::Jump || action == Action::DoubleJump || action == Action::Fall || action == Action::WallJump ||
                    action == Action::WallJumpFall || action == Action::PoleLeap || action == Action::BurstLeap || action == Action::ClimbLeap || action == Action::Dive || IsGliding() ||
                    (action == Action::FlareKick && m_actionTime > kKickTime) ||
                    (action == Action::LongJump && m_actionTime >= kLongJumpTime);
  if (!fits || !m_mayBlast || onGround || world.FindHit(position - Vector{0, kSole, 0}, {0, -kClear, 0}, 0))
    return false;
  Change(Action::GroundBlast);
  m_mayBlast = false;
  return true;
}

// CPlayerObject::UpdateBattleCamTargets (this name in Vexx Decompiled is a guess): nothing to stand on is half a unit in front of him.
bool Vexx::IsAtEdge(const SolidWorld& world) const {
  constexpr float kAhead = 0.5f, kBelow = 1.5f;
  const Vector ahead = Forward() * kAhead;
  if (world.FindHit(position, ahead, 0))
    return false;
  const auto floor = world.FindHit(position + ahead, {0, -kBelow, 0}, 0);
  return !floor || IsWall(*floor);
}

// PunchAttackAdvance, Punch3AltChargeAdvance and Punch3AltChargeHoldAdvance
void Vexx::Slash(const VexxSettings& settings, const SolidWorld& world, bool attackHeld) {
  // He brakes with a quarter of the usual grip, and the animation carries him forward.
  constexpr float kGrip = 0.25f;
  m_slashSpeed = std::max(m_slashSpeed - kGrip * settings.runSpeed / settings.slowDownTime * kStep, 0.0f);
  Clip clip = CurrentClip(settings);
  const float time = ClipEnd(settings, clip);
  float carried = 0;
  if (const auto* forward = action == Action::Slash1   ? &settings.attack.slash1
                            : action == Action::Slash2 ? &settings.attack.slash2
                            : action == Action::Slash3 ? &settings.attack.slash3
                                                       : nullptr)
    carried = ClipSpeed(settings, clip, *forward);
  velocity = SlashWay() * (m_slashSpeed + carried);
  // The three slashes do not carry him over an edge.
  if ((action == Action::Slash1 || action == Action::Slash2 || action == Action::Slash3) && IsAtEdge(world)) {
    m_slashSpeed = 0;
    velocity = {};
  }

  m_wasReleased = m_wasReleased || !attackHeld;
  if (action == Action::Charge) {
    if (m_actionTime >= time)
      Change(m_wasReleased ? Action::Smash : Action::ChargeHold);
    return;
  }
  if (action == Action::ChargeHold) {
    if (!attackHeld)
      Change(m_actionTime < settings.leastCharge ? Action::Smash : Action::ChargedSmash);
    else if (m_actionTime > settings.mostCharge)
      Change(Action::ChargedSmash);
    return;
  }
  // The stick ends the three slashes early.
  constexpr float kLonger = 0.4f;
  const float until = action == Action::Slash1   ? settings.slash1Time + kLonger
                      : action == Action::Slash2 ? settings.slash2Time + kLonger
                      : action == Action::Slash3 ? settings.slash3Time
                                                 : time;
  if (m_actionTime > until && m_isPushed)
    Change(Action::Move);
  else if (m_actionTime >= time)
    Change(Action::Idle);
}

// The advance functions of the attacks in the air
void Vexx::AttackInAir(const VexxSettings& settings) {
  const float gravity = kGravity * settings.gravity * kStep;
  const float time = ClipEnd(settings, CurrentClip(settings));
  const auto end = [&] {
    if (onGround)
      Land(settings);
    else
      Change(Action::Fall);
  };
  switch (action) {
  case Action::Uppercut: { // his animation carries him up
    std::vector<float> rise = settings.attack.uppercut;
    for (float& height : rise)
      height = std::max(height, 0.0f); // first he only bends his knees, which does not move him
    velocity = {0, ClipSpeed(settings, CurrentClip(settings), rise), 0};
    if (m_dash) { // DashUppercutAdvance
      const float part = m_actionTime / settings.dashSpeedUpTime;
      const float left = 1 - std::clamp((m_actionTime - settings.dashSpeedUpTime) / settings.dashSlowDownTime, 0.0f, 1.0f);
      velocity = velocity + Forward() * (part < 1 ? *m_dash + part * part * (settings.dashSpeed - *m_dash) : settings.dashSpeed * left * left);
    }
    if (m_actionTime >= time) {
      velocity[1] = -gravity; // it was his animation that moved him, so nothing is left of that
      end();
    }
    break;
  }
  case Action::ThrowFireInAir:
  case Action::FlareKick: // three times the gravity on the way up
    ControlInAir(settings);
    velocity[1] -= velocity[1] > 0 ? gravity * 3 : gravity;
    if (m_actionTime >= time)
      end();
    break;
  case Action::CancelJump:
    ControlInAir(settings);
    velocity[1] -= gravity * 1.5f;
    if (m_actionTime >= time)
      end();
    break;
  case Action::GroundBlast: // GroundBlastAdvance: he stops in the air for a moment. Then he shoots down, which pushes him up.
    if (constexpr float kHold = 0.5f; /* not the 0.33 of jinx.atr, which the released game does not read */ m_actionTime + kStep < kHold) {
      constexpr float kSlowerFall = 0.6f * 0.6f; // so he still sinks a little
      const float slower = settings.blastSlowing * settings.blastSlowing;
      velocity = {velocity[0] * slower, velocity[1] * kSlowerFall, velocity[2] * slower};
    }
    velocity[1] -= gravity;
    if (m_actionTime >= settings.blastShotTime && m_actionTime - kStep < settings.blastShotTime)
      velocity[1] = settings.blastRecoil - gravity;
    if (m_actionTime >= time)
      end();
    break;
  default: // Dive: he cannot steer
    velocity[1] -= gravity;
    break;
  }
  CountFall();
}

// CPlayerObject::Update: the time of a fall only counts while he falls faster than 1 m/s and may steer. Any other moment in the air starts
// it anew: the top of a jump, the pause of the ground blast, a push upwards, a launch that takes the steering away.
void Vexx::CountFall(bool counts) {
  if (!counts)
    return;
  if (velocity[1] <= -1 && m_airControl > 0)
    m_fallTime += kStep;
  else
    m_fallTime = 0;
}

} // namespace vexxed
