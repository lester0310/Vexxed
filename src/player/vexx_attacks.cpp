// The attacks of Vexx. They follow AttemptToHandleActionButtonPress in player_claw_slash.cpp, AttemptToHandleUppercut in
// player_attack_combo1.cpp, AttemptToHandleCrouchButtonPress in fn_8017738c.cpp and the functions named below. They
// only move him: whom he hits is in src/creatures.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

bool Vexx::IsSlashing() const {
  return action == Action::Slash1 || action == Action::Slash2 || action == Action::Slash3 || action == Action::Charge ||
         action == Action::ChargeHold || action == Action::Smash || action == Action::ChargedSmash || action == Action::Launch;
}

bool Vexx::IsAttackingInAir() const {
  return action == Action::Uppercut || action == Action::FlareKick || action == Action::GroundBlast || action == Action::CancelJump ||
         action == Action::Dive;
}

float Vexx::ClipTime(const VexxSettings& settings, Clip clip) {
  const auto& animation = settings.Get(clip);
  return animation.length / animation.speed;
}

// PunchAttackSetup: before each slash he can turn, but not all the way around.
void Vexx::StartSlash(const VexxSettings& settings, Action slash) {
  TurnTo(settings.slashTurn * kRadians);
  Change(slash);
}

// Returns false if the button does nothing at this moment. Then it is tried again for a short time.
bool Vexx::PressAttack(const VexxSettings& settings) {
  if (IsStone())
    return false;
  constexpr float kHighJumpTime = 0.15f; // before he can kick out of a high jump
  const auto kick = [&] {
    if (m_fallTime >= settings.diveTime) {
      Change(Action::Dive);
      return true;
    }
    if (!m_mayKick)
      return false;
    StartInAir(Action::FlareKick, settings.kickSpeed);
    m_mayKick = false;
    return true;
  };
  switch (action) {
  case Action::Idle:
  case Action::Move:
    StartSlash(settings, Action::Slash1);
    return true;
  case Action::Crouch:
  case Action::CrouchedSkid:
    StartUppercut();
    return true;
  case Action::Slash1:
  case Action::Slash2:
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
  case Action::Jump:
  case Action::DoubleJump:
  case Action::Fall:
  case Action::WallJump:
  case Action::WallJumpFall:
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

void Vexx::StartInAir(Action next, float upSpeed) {
  Change(next);
  velocity[1] = upSpeed;
  onGround = false;
  m_isStuck = false;
  m_fallTime = 0;
}

// UppercutSetup. DashUppercutSetup, for one while running, is the same here: the files of the game do not contain the
// three numbers that it would need to dash.
void Vexx::StartUppercut() {
  TurnTo(kPi);
  Change(Action::Uppercut);
  velocity = {};
}

// AttemptToHandleCrouchButtonPress and fn_801982B8: only if nothing is right below him. Once in each jump
bool Vexx::StartGroundBlast(const SolidWorld& world) {
  constexpr float kClear = 0.4f, kLongJumpTime = 0.3f;
  const bool fits = action == Action::Jump || action == Action::DoubleJump || action == Action::Fall || action == Action::WallJump ||
                    action == Action::WallJumpFall || action == Action::PoleLeap || action == Action::FlareKick || action == Action::BurstLeap || IsGliding() ||
                    (action == Action::LongJump && m_actionTime >= kLongJumpTime);
  if (!fits || !m_mayBlast || onGround || world.FindHit(position - Vector{0, kSole, 0}, {0, -kClear, 0}, 0))
    return false;
  Change(Action::GroundBlast);
  m_mayBlast = false;
  return true;
}

// PunchAttackAdvance, Punch3AltChargeAdvance and Punch3AltChargeHoldAdvance
void Vexx::Slash(const VexxSettings& settings, bool attackHeld) {
  // He brakes with a quarter of the usual grip, and the animation carries him forward.
  constexpr float kGrip = 0.25f;
  m_slashSpeed = std::max(m_slashSpeed - kGrip * settings.runSpeed / settings.slowDownTime * kStep, 0.0f);
  Clip clip = CurrentClip(settings);
  const float time = ClipTime(settings, clip);
  float carried = 0;
  if (const auto* forward = action == Action::Slash1   ? &settings.attack.slash1
                            : action == Action::Slash2 ? &settings.attack.slash2
                            : action == Action::Slash3 ? &settings.attack.slash3
                                                       : nullptr)
    carried = (At(*forward, m_actionTime / time) - At(*forward, (m_actionTime - kStep) / time)) / kStep;
  velocity = Direction(Cross(m_ground, {std::cos(yaw), 0, -std::sin(yaw)}), Forward()) * (m_slashSpeed + carried);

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
  const float time = ClipTime(settings, CurrentClip(settings));
  const auto end = [&] {
    if (onGround)
      Land(settings);
    else
      Change(Action::Fall);
  };
  switch (action) {
  case Action::Uppercut: { // his animation carries him up
    const auto& rise = settings.attack.uppercut;
    const float last = At(rise, (m_actionTime - kStep) / time);
    // First he only bends his knees. That does not move him.
    velocity = {0, (std::max(At(rise, m_actionTime / time), 0.0f) - std::max(last, 0.0f)) / kStep, 0};
    if (m_actionTime >= time)
      end();
    break;
  }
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
    if (m_actionTime < settings.blastHoldTime) {
      const float slower = settings.blastSlowing * settings.blastSlowing;
      velocity = {velocity[0] * slower, 0, velocity[2] * slower};
    } else {
      velocity[1] -= gravity;
    }
    if (m_actionTime >= settings.blastShotTime && m_actionTime - kStep < settings.blastShotTime)
      velocity[1] = settings.blastRecoil;
    if (m_actionTime >= time)
      end();
    break;
  default: // Dive: he cannot steer
    velocity[1] -= gravity;
    break;
  }
  if (velocity[1] <= -1)
    m_fallTime += kStep;
}

} // namespace vexxed
