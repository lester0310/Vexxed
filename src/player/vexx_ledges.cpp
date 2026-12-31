// Vexx at a ledge: taking it, hanging, moving along it and pulling himself up. It follows GrabLedge, JinxCanStandHere,
// LedgeHangAdvance, the two LedgeShimmy advances and LedgePullupAdvance in PlayerObject.cpp of Vexx Decompiled.
// See docs/notes/walls-and-ledges.md.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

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
void Vexx::PressJumpAtLedge(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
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
    m_pullUpWay = {};
    m_pullUpEnd = position + Turned({At(settings.ledge.pullUpRight, 1), 0, -At(settings.ledge.pullUpForward, 1)}, yaw);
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

// LedgePullupAdvance: his animation carries him, also back a little at first and then forward onto the ledge.
void Vexx::PullUp(const VexxSettings& settings, const SolidWorld& world) {
  const float length = ClipTime(settings, Clip::PullUp), end = ClipEnd(settings, Clip::PullUp), part = std::min(m_actionTime + kStep, end) / length;
  const auto wayAt = [&](float at) {
    return Turned({At(settings.ledge.pullUpRight, at), At(settings.ledge.pullUp, at), -At(settings.ledge.pullUpForward, at)}, yaw);
  };
  const Vector way = wayAt(part) * CarriedPart(settings, m_actionTime + kStep); // he begins slowly
  Vector step = way - m_pullUpWay;
  m_pullUpWay = way;
  // What he holds on to does not stop him here (ShouldCollideWith), everything else does. After the first moment it throws him back from
  // the ledge instead (m_blockingTouches in LedgePullupAdvance); before that he only slides along it.
  constexpr float kFirstTime = 0.2f;
  const std::size_t held = m_hands.Object();
  std::optional<Hit> first;
  for (const float height : {kFeet, kMiddle, kHead})
    for (const Hit& hit : world.FindTouches(position + Vector{0, height, 0}, step, kRadius))
      if (hit.object != held && (!first || hit.fraction < first->fraction))
        first = hit;
  // The wall that he climbs past does not count: only what has come over his head since he began (CanPullUp).
  constexpr float kThin = 0.15f;
  const bool isUnderSomething = step[1] > 0 && world.FindHit(position + Vector{0, kHead, 0}, {0, step[1], 0}, kThin);
  if (m_actionTime > kFirstTime && (first || isUnderSomething))
    return LetGo(5, 5);
  if (first) {
    const Vector rest = step * (1 - first->fraction);
    step = step * first->fraction + rest - first->normal * Dot(rest, first->normal);
  }
  position = position + step;
  m_pullUpPart = std::min(m_actionTime / end, 1.0f);
  m_pullUpHeight = At(settings.ledge.pullUp, 1);
  m_pullUpEnd = position + wayAt(end / length) - way;
  if (m_actionTime < end)
    return;
  position[1] = m_pullUpStart + m_pullUpHeight; // the animation ends a picture early
  onGround = true;
  m_ground = {0, 1, 0};
  m_isSlippery = false;
  m_friction = 1;
  Change(m_crouchHeld ? Action::Crouch : Action::Idle);
}

} // namespace vexxed
