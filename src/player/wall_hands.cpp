#include "wall_hands.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr float kRadius = 0.1f; // of the ball that feels for a hold

// Whether he touched the inside of a triangle on which he can hold, not its edge or corner.
bool IsHold(const Hit& hit) {
  return WallHands::IsClimbable(hit) && Length(hit.edge) == 0 && Dot(hit.normal, hit.surface) > 0.9999f;
}

// CanGrab: `normal` is that of the wall he comes from, `step` where the hand goes. Into an inner corner, the wall may turn
// by 110 degrees, around an outer one by 150.
bool CanGoOnTo(const Hit& hit, const Vector& normal, const Vector& step) {
  constexpr float kInner = -0.342020143f, kOuter = -0.866025404f; // cos 110, cos 150
  return IsHold(hit) && Dot(normal, hit.normal) >= (Dot(hit.normal, step) < 0 ? kInner : kOuter);
}

// CanGrabNearby: straight to the wall. If there is none, the wall ended, and may go on around the corner.
std::optional<Hit> FindNearby(const SolidWorld& world, const Vector& from, const Vector& normal, const Vector& step) {
  constexpr float kToWall = 2.5f * kRadius, kBack = 4 * kRadius;
  const Vector toWall = normal * -kToWall;
  auto hit = world.FindHit(from, toWall, kRadius);
  if (!hit)
    hit = world.FindHit(from + toWall, Direction(step, {}) * -kBack, kRadius);
  return hit && CanGoOnTo(*hit, normal, step) ? hit : std::nullopt;
}

// CWallClimber::Move: where the hand is after this step, or nothing
std::optional<Hit> FindNext(const SolidWorld& world, const Vector& place, const Vector& normal, const Vector& step) {
  constexpr float kLift = 1.05f * kRadius, kFarther = 3 * kRadius;
  constexpr float kLeast = 0.05f, kPart = 0.95f; // of the step, if something is in the way
  const Vector start = place + normal * kLift;
  const auto blocked = world.FindHit(start, step, kRadius);
  if (blocked) {
    if (CanGoOnTo(*blocked, normal, step))
      return blocked;
    return blocked->fraction >= kLeast ? FindNearby(world, start + step * (blocked->fraction * kPart), normal, step) : std::nullopt;
  }
  const Vector end = start + step;
  if (const auto hit = FindNearby(world, end, normal, step))
    return hit;
  // Over a gap or a ridge
  const Vector farther = Direction(step, {}) * kFarther;
  const auto ahead = world.FindHit(end, farther, kRadius);
  if (!ahead)
    return FindNearby(world, end + farther, normal, step);
  return CanGoOnTo(*ahead, normal, step) ? ahead : std::nullopt;
}

} // namespace

// CPlayerObject::GrabCliff
bool WallHands::Grab(const SolidWorld& world, const Hit& hit, float aside) {
  if (!IsHold(hit))
    return false;
  m_hands.fill({hit.point, hit.normal, hit.object, hit.types});
  Move(world, kLeft, -aside, 0);
  Move(world, kRight, aside, 0);
  return true;
}

bool WallHands::Move(const SolidWorld& world, Side side, float right, float up) {
  constexpr float kOff = 0.01f; // a little away from the wall, so that small bumps do not matter
  if (right == 0 && up == 0)
    return true;
  Hand& hand = m_hands[side];
  const Vector& normal = hand.normal;
  const Vector upward = Vector{0, 1, 0} - normal * normal[1];
  if (Length(upward) < 0.001f) // a floor or a ceiling has no direction that is up
    return false;
  const Vector wallUp = Direction(upward, {}), wallRight = Cross(wallUp, normal);
  const auto next = FindNext(world, hand.place, normal, wallRight * right + wallUp * up + normal * kOff);
  if (!next)
    return false;
  hand = {next->point, next->normal, next->object, next->types};
  return true;
}

Vector WallHands::Middle() const { return (Place(kLeft) + Place(kRight)) * 0.5f; }

void WallHands::Carry(const Matrix& change) {
  for (Hand& hand : m_hands) {
    const Vector tip = Transform(change, hand.place + hand.normal);
    hand.place = Transform(change, hand.place);
    hand.normal = Direction(tip - hand.place, hand.normal);
  }
}

// OrientPlayerOnCliff
float WallHands::Yaw() const {
  const Vector away = m_hands[kLeft].normal + m_hands[kRight].normal;
  return std::atan2(away[0], away[2]);
}

} // namespace vexxed
