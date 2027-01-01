// How Vexx pushes heavy things, and lifts, carries and throws others. It follows ShouldBeginPushing, BeginPushing and PushAdvance, and the
// functions for a "CarriedActor" and "CarryingActor", in PlayerObject.cpp of Vexx Decompiled. Where the thing itself is:
// src/game/carried_things.cpp
//
// Not known yet: in the original, what he pushes also gets his own speed. Only the crates in podling_garden can be pushed, and links move them
// while he is in the mode "push". Whether their own speed moves them too was not compared with the console, so here only the links do.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

bool Vexx::CanLift() const {
  return onGround && !m_carries && !IsDying() && (action == Action::Idle || action == Action::Move || action == Action::Skid || IsSneaking());
}

void Vexx::Lift() {
  m_carries = true;
  m_threw = false;
  Change(Action::Lift);
}

void Vexx::LoseBurden() {
  if (!m_carries)
    return;
  m_carries = false;
  if (action >= Action::Lift && action <= Action::CarryWalk)
    Change(Action::Idle);
  else if (action == Action::CarryJump || action == Action::CarryFall)
    Change(Action::Fall);
}

// Anything else that he does, or that happens to him, lets it fall: CPlayerObject::DropCarriedActor
void Vexx::DropWhenBusy() {
  if (m_carries && !(action >= Action::Lift && action <= Action::ThrowInAir))
    m_carries = false;
}

bool Vexx::PressThrow() {
  if (!m_carries)
    return false;
  if (action == Action::CarryIdle || action == Action::CarryWalk) {
    Change(Action::Throw);
    return true;
  }
  if (action != Action::CarryJump && action != Action::CarryFall)
    return false;
  Change(Action::ThrowInAir);
  m_carries = false;
  m_threw = true;
  return true;
}

void Vexx::Carry(const VexxSettings& settings, const Vector& ahead) {
  constexpr float kThrowTime = 0.3f, kLeastSpeed = 0.01f;
  switch (action) {
  case Action::Lift:
    Accelerate(settings, Direction(velocity, ahead), 0);
    if (m_actionTime >= ClipEnd(settings, Clip::Lift))
      Change(Action::CarryIdle);
    break;
  case Action::Throw:
    Accelerate(settings, Direction(velocity, ahead), 0);
    if (m_carries && m_actionTime >= kThrowTime) {
      m_carries = false;
      m_threw = true;
    }
    if (m_actionTime >= ClipEnd(settings, Clip::Throw))
      Change(Action::Idle);
    break;
  default:
    Accelerate(settings, ahead, m_wantedSpeed);
    if (const Action next = m_wantedSpeed > kLeastSpeed ? Action::CarryWalk : Action::CarryIdle; next != action)
      Change(next);
  }
}

bool Vexx::StartPushing(const VexxSettings& settings) {
  const bool walks = action == Action::Idle || action == Action::Move || action == Action::Crouch || action == Action::CrouchedSkid;
  if (!walks || !m_wall || !m_wall->isPushable || m_carries)
    return false;
  const Vector away = Direction({m_wall->normal[0], 0, m_wall->normal[2]}, {});
  if (-Dot(Forward(), away) < std::cos(settings.knockbackMaxAngle * kRadians))
    return false;
  yaw = YawOf(away * -1);
  m_pushWay = Forward(); // links may turn him while he pushes, but he goes on in this direction
  m_walkDirection = Direction(Cross(m_ground, {std::cos(yaw), 0, -std::sin(yaw)}), Forward()); // BeginPushing
  velocity = {};
  Change(Action::Push);
  return true;
}

void Vexx::Push(const VexxSettings& settings) {
  constexpr float kLeastSpeed = 0.01f;
  Accelerate(settings, m_pushWay, m_wantedSpeed);
  if (m_wantedSpeed < kLeastSpeed || Dot(Forward(), ForwardOf(m_wantedYaw)) < 0) {
    position = position - Forward() * kLeastSpeed; // away from it, so that he does not begin again at once
    Change(Action::Idle);
  }
}

} // namespace vexxed
