// How Vexx climbs poles, and stands on top of them. Every function names the one of the original that it follows.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;
using namespace vexx_body;

constexpr float kPushed = 0.3f;      // how far the stick must be pushed, to each side
constexpr float kBelowHands = 0.3f, kFromPole = 0.07f; // where he is, from the middle of his hands
constexpr float kTurn = 2 * kPi;     // around the pole, in a second

} // namespace

Vector Vexx::PlaceOnPole() const {
  return m_pole.middle + Vector{0, m_poleHands - kBelowHands, 0} - Forward() * kFromPole;
}
Vector Vexx::PlaceOnTop() const { return m_pole.middle + Vector{0, m_pole.half + kSole, 0}; }

// CActor::Move, as he uses it here: all the way or not at all
bool Vexx::MoveOnPole(const SolidWorld& world, const Vector& place) {
  if (FindBodyHit(world, position, place - position))
    return false;
  position = place;
  return true;
}

// CheckForPoleActorCollisions in player_swim_boost.cpp and GrabPole in player_water_leap.cpp: a pole that is near is
// enough. He does not need to look at it, or to press anything.
bool Vexx::GrabPole(const SolidWorld& world) {
  constexpr float kNear = 0.75f, kNearOnGround = 0.25f, kAbove = 0.5f, kTop = 0.25f;
  // CActor::Advance of the player and CheckForPoleActorCollisions. After a leap only the time counts, so he can take the next pole.
  if (IsOnPole() || m_poleDelay > 0 || IsDying())
    return false;
  const Pole* found = nullptr; // Where several are at the same place, the original keeps the last one.
  for (const Pole& pole : world.Poles()) {
    const float height = position[1] - pole.middle[1];
    if (std::hypot(position[0] - pole.middle[0], position[2] - pole.middle[2]) < (onGround ? kNearOnGround : kNear) &&
        pole.isActive && height <= pole.half + kAbove && height >= -pole.half)
      found = &pole;
  }
  if (found == nullptr)
    return false;
  m_pole = *found;
  m_poleNumber = static_cast<std::size_t>(found - world.Poles().data());
  if (power == Power::Glide)
    power = Power::None;
  onGround = false;
  m_isStuck = false;
  m_fallTime = 0;
  velocity = {};
  if (position[1] >= m_pole.middle[1] + m_pole.half - kTop) {
    Change(Action::PoleSit);
    m_landsOnPole = true;
    position = PlaceOnTop();
    return true;
  }
  HoldPoleSide();
  return true;
}

void Vexx::HoldPoleSide() {
  constexpr float kRaise = 0.3f;
  const Vector way = m_pole.middle - position;
  if (std::hypot(way[0], way[2]) > 0)
    yaw = YawOf(way);
  m_poleHands = position[1] + kRaise + kBelowHands - m_pole.middle[1];
  position = PlaceOnPole();
  m_poleLeft = true;
  Change(Action::PoleIdle);
}

// He turns around the pole. If something is in the way, the original puts him there all the same.
void Vexx::TurnAroundPole(const VexxControls& controls) {
  if (std::fabs(controls.right) <= kPushed)
    return;
  yaw = ModAngle(yaw + controls.right * kTurn * kStep);
  position = PlaceOnPole();
}

void Vexx::HoldPole(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  // KeepOnPoleWhileClimbingIt and KeepOnPoleWhileSittingOnIt: the pole may have moved or turned, and takes him along.
  const Pole last = m_pole;
  if (m_poleNumber < world.Poles().size())
    m_pole = world.Poles()[m_poleNumber];
  yaw = ModAngle(yaw + m_pole.yaw - last.yaw);
  if (action == Action::PoleOnto) {
    position = position + (m_pole.middle - last.middle);
    m_pullUpStart += m_pole.middle[1] - last.middle[1];
    return ClimbOntoPole(settings);
  }
  if (action == Action::PoleSit) { // PoleSitAdvance
    if (m_landsOnPole && m_actionTime >= ClipEnd(settings, Clip::PoleLand))
      m_landsOnPole = false;
    if (m_pole.middle != last.middle && !MoveOnPole(world, PlaceOnTop())) // something is in the way
      return Change(Action::Fall);
    return TurnTo(kTurn * kStep);
  }
  const bool isFree = MoveOnPole(world, PlaceOnPole()); // KeepOnPoleWhileClimbingIt
  if (action == Action::PoleClimb && !isFree)
    return Change(Action::PoleIdle);
  if (!m_pole.isActive) // it is gone
    return Change(Action::Fall);
  const bool goesUp = controls.forward > kPushed, goesDown = controls.forward < -kPushed;
  if (action == Action::PoleIdle) { // PoleIdleAdvance
    if (goesDown)
      return Change(Action::PoleSlide);
    TurnAroundPole(controls);
    constexpr float kRoomAbove = 0.7f, kThin = 0.1f;
    if (goesUp && isFree && !world.FindHit(position, {0, kRoomAbove, 0}, kThin)) {
      // PoleClimbSetup asks for another moment of the animation for each hand. The animation begins after that, from its start.
      Change(Action::PoleClimb);
    }
    return;
  }
  TurnAroundPole(controls);
  if (action == Action::PoleClimb ? goesUp : goesDown)
    MoveAlongPole(world);
  else
    Change(Action::PoleIdle);
}

// PoleClimbAdvance, PoleDownAdvance and MoveActiveHandPoleClimbing
void Vexx::MoveAlongPole(const SolidWorld& world) {
  constexpr float kSpeed = 3, kAtTop = 0.05f;
  const bool goesUp = action == Action::PoleClimb;
  const float before = m_poleHands;
  if (goesUp) {
    // In one second of the animation, both hands reach up once. From notes in it: the right one moves first.
    constexpr float kRightHand = 0.0667f, kLeftHand = 0.5667f;
    constexpr float kRests[2][2] = {{0.1667f, 0.3333f}, {0.6667f, 0.8333f}};
    constexpr float kRounding = 0.0001f;
    const float time = std::fmod(m_actionTime + kStep, 1.0f) + kRounding;
    m_poleLeft = time < kRightHand ? m_poleLeft : time >= kLeftHand;
    for (const auto& [start, end] : kRests) {
      if (time >= start && time < end)
        return;
    }
  }
  m_poleHands = std::clamp(m_poleHands + (goesUp ? kSpeed : -kSpeed) * kStep, -m_pole.half, std::max(m_pole.half, before));
  const auto blocked = FindBodyHit(world, position, PlaceOnPole() - position);
  if (blocked) {
    m_poleHands = before;
    if (goesUp)
      return;
    // HandleCollisionToActor: all that his feet touch is the ground, also if it is steep.
    return blocked->isFoot ? StepOffPole() : Change(Action::Fall);
  }
  position = PlaceOnPole();
  if (!goesUp && m_poleHands == before)
    return Change(Action::Fall); // its lower end
  // TestForGoingToPoleSit and PoleClimbOnSetup
  if (goesUp && m_poleHands >= m_pole.half - kAtTop) {
    constexpr float kLower = 0.35f;
    Change(Action::PoleOnto);
    m_pullUpStart = position[1] - kLower;
    position[1] = m_pullUpStart;
  }
}

// He reaches the ground: he turns around, and takes a step away. Otherwise he would grab the pole again.
void Vexx::StepOffPole() {
  constexpr float kAwaySpeed = 6, kDelay = 0.25f;
  yaw = ModAngle(yaw + kPi);
  Change(Action::Idle);
  velocity = Forward() * kAwaySpeed;
  m_poleDelay = kDelay;
  onGround = true;
  m_isSlippery = false;
  m_friction = 1;
  m_ground = {0, 1, 0};
  m_edge = {};
}

// PoleClimbOnAdvance: his animation shows him on the way to the top. He is there when it is over.
void Vexx::ClimbOntoPole(const VexxSettings& settings) {
  const float end = ClipEnd(settings, Clip::PoleOnto), part = std::min(m_actionTime + kStep, end) / ClipTime(settings, Clip::PoleOnto);
  position[1] = m_pullUpStart;
  bob = At(settings.climb.poleOnto, part);
  if (m_actionTime < end)
    return;
  Change(Action::PoleSit);
  m_landsOnPole = false;
  position = PlaceOnTop();
}

// AttemptToHandleJumpButtonPress, PoleClimbLeapSetup and PoleSitLeapSetup
void Vexx::LeapFromPole(const VexxSettings& settings) {
  constexpr float kDelay = 0.25f;
  if (action == Action::PoleSlide)
    return;
  if (action == Action::PoleSit && m_crouchHeld && !IsStone()) { // AttemptToHandlePulseJump
    m_poleDelay = kDelay;
    velocity = {};
    return StartJump(settings, Action::HighJump);
  }
  if (action == Action::PoleSit || action == Action::PoleOnto) {
    TurnTo(kPi);
    velocity = Forward() * (settings.poleTopLeapSpeed * m_wantedSpeed / TopSpeed(settings)) + Vector{0, settings.poleTopLeapUpSpeed, 0};
  } else {
    yaw = ModAngle(yaw + kPi);
    velocity = Forward() * settings.poleLeapSpeed + Vector{0, settings.poleLeapUpSpeed, 0};
  }
  Change(Action::PoleLeap);
  m_poleDelay = kDelay;
  m_sinceJumpPressed = 1000;
}

} // namespace vexxed
