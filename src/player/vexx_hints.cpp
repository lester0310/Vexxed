// What a press of Jump, Attack or Crouch would do now, for the buttons on a touchscreen. It changes nothing and repeats no rule: each
// answer names the function that decides it when the button is really pressed. Whether there is room below him for a ground blast is not
// looked up here; the press itself still checks it.
#include "player/vexx.hpp"

namespace vexxed {

TouchHints Vexx::ButtonHints(const VexxSettings& settings) const {
  TouchHints out;
  constexpr float kHighJumpTime = 0.15f, kKickTime = 0.35f, kLongJumpTime = 0.3f; // as in PressAttack and StartGroundBlast
  const auto fade = [&](bool jump, bool attack, bool crouch) { out.jumpFaded = jump, out.attackFaded = attack, out.crouchFaded = crouch; };
  out.isRunning = m_isPushed && !m_afterLongJump && (action == Action::Move || action == Action::Skid || action == Action::CrouchedSkid ||
                                                     (action == Action::Crouch && HorizontalSpeed() > 0));
  if (IsStone())
    out.jump = TouchIcon::StoneJump;
  if (m_isBurning)
    out.attack = TouchIcon::Fireball;

  if (IsDying() || IsSuffering() || IsDangling() || IsPosing() || IsGettingPower() || IsFlying() || action == Action::FakeRun ||
      action == Action::Shocked || action == Action::Struggle || action == Action::BreakFree) {
    out.isHeld = action == Action::Struggle;
    fade(true, true, true);
  } else if (IsSwimming()) { // Swim: the swim button moves him, Jump leaves the surface, Crouch dives from it
    out.jump = TouchIcon::HopOut, out.attack = TouchIcon::Swim, out.crouch = TouchIcon::Dive;
    out.attackSwims = true;
    fade(!IsAtSurface(), action == Action::Drown || action == Action::LeapToShore, !IsAtSurface());
  } else if (IsHanging()) { // PressAttack lets go; the jump pulls him up
    out.jump = TouchIcon::PullUp, out.attack = TouchIcon::LetGo;
    fade(false, false, true);
  } else if (action == Action::WallGrab) {
    out.jump = TouchIcon::WallJump;
    fade(false, true, true);
  } else if (IsOnWall()) {
    out.jump = TouchIcon::Leap;
    fade(false, true, true);
  } else if (IsOnBar() || IsOnPole() || action == Action::PullUp) {
    fade(action == Action::PullUp, action != Action::PoleSit, true);
  } else if (m_carries || action == Action::Lift || action == Action::Throw || action == Action::ThrowInAir) { // PressThrow
    out.attack = TouchIcon::Throw;
    fade(!onGround || (action != Action::CarryIdle && action != Action::CarryWalk), !m_carries, true);
  } else if (!onGround) {
    const bool dives = m_fallTime >= settings.diveTime;
    bool kicks = false, blasts = false;
    switch (action) { // PressAttack and its kick()
    case Action::HighJump: kicks = m_actionTime > kHighJumpTime && (dives || m_mayKick); break;
    case Action::Jump: case Action::DoubleJump: case Action::Fall: case Action::WallJump: case Action::WallJumpFall: case Action::ClimbLeap:
    case Action::BurstLeap: case Action::Glide: case Action::GlideDive: case Action::GlideBrake:
      kicks = dives || m_mayKick;
      break;
    case Action::Dive: kicks = m_mayKick; break;
    default: break;
    }
    switch (action) { // StartGroundBlast
    case Action::Jump: case Action::DoubleJump: case Action::Fall: case Action::WallJump: case Action::WallJumpFall: case Action::PoleLeap:
    case Action::BurstLeap: case Action::ClimbLeap: case Action::Dive: case Action::Glide: case Action::GlideDive: case Action::GlideBrake:
      blasts = true;
      break;
    case Action::FlareKick: blasts = m_actionTime > kKickTime; break;
    case Action::LongJump: blasts = m_actionTime >= kLongJumpTime; break;
    default: break;
    }
    if (!IsStone()) {
      out.attack = m_isBurning && action != Action::HighJump ? TouchIcon::Fireball : TouchIcon::Kick;
      out.crouch = TouchIcon::GroundBlast;
    }
    // Jump ends an uppercut or a dive. Everywhere else in the air it does nothing, but an early press still counts after landing.
    fade(action != Action::Uppercut && action != Action::Dive, IsStone() || !kicks, IsStone() || !blasts || !m_mayBlast);
  } else if (IsStone()) { // too heavy for the other jumps, and PressAttack refuses
    fade(false, true, false);
  } else if (action == Action::Idle || action == Action::Move || action == Action::Skid || IsCrouched() || IsSneaking()) {
    // PressCrouch, then CrouchedJump and PressAttack
    out.canFlick = true;
    out.flickJump = out.isRunning ? TouchIcon::LongJump : TouchIcon::HighJump;
    out.flickAttack = action == Action::Move || action == Action::Skid || action == Action::CrouchedSkid ? TouchIcon::DashUppercut : TouchIcon::Uppercut;
  } else if (IsSlashing()) { // he jumps out of slashes only together with crouching
    fade(action != Action::Stab && action != Action::LastStab, false, false);
  } else if (action != Action::LandHard && action != Action::LandSplat && action != Action::DiveLand && action != Action::Slide) {
    fade(false, true, true); // something else on the ground, such as looking around
  }
  return out;
}

} // namespace vexxed
