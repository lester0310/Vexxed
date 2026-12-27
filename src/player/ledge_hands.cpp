#include "ledge_hands.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr float kPi = 3.14159265f;
constexpr float kRadius = 0.1f; // of the ball that feels for a hold
constexpr float kFlat = 0.2f;   // height of the direction of the steepest surface that he can hold on to

// Turns something around the vertical axis.
Vector Turn(const Vector& v, float angle) {
  const float s = std::sin(angle), c = std::cos(angle);
  return {c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]};
}

std::optional<Hit> FindLedge(const SolidWorld& world, const Vector& above, float down) {
  const auto hit = world.FindHit(above, {0, -down, 0}, kRadius);
  const bool isLedge = hit && (hit->kinds & CollisionMesh::Face::kLedge) != 0 && hit->surface[1] > kFlat;
  return isLedge ? hit : std::nullopt;
}

// Validate
bool IsHold(const SolidWorld& world, const Vector& place) {
  constexpr float kAbove = 0.2f, kDown = 0.4f;
  return FindLedge(world, place + Vector{0, kAbove, 0}, kDown).has_value();
}

} // namespace

// TestThisPosition: first the wall, then the ledge on top of it.
bool LedgeHands::TryHold(const SolidWorld& world, Hand& hand, const Vector& start, const Vector& movement) {
  constexpr float kInside = 0.02f, kAbove = 0.3f, kDown = 0.5f;
  const auto wall = world.FindHit(start, movement, kRadius);
  if (!wall)
    return false;
  const float away = std::atan2(wall->surface[0], wall->surface[2]);
  const auto ledge = FindLedge(world, wall->point + Turn({0, kAbove, -kInside}, away), kDown);
  if (!ledge)
    return false;
  // In the original, he takes this hold, and lets go of it again in the next moment.
  if (!IsHold(world, ledge->point))
    return false;
  hand = {ledge->point, away, ledge->object, ledge->types};
  return true;
}

// Reestablish: straight ahead, or else farther to both sides, where the wall may go on around a corner.
bool LedgeHands::FindHold(const SolidWorld& world, Hand& hand) {
  constexpr float kBelow = 0.1f, kReach = 0.15f, kFarther = 4, kAside = 65 * kPi / 180;
  for (const float turn : {0.0f, kAside, -kAside}) {
    const Vector back = Turn({0, 0, kReach}, hand.away + turn);
    if (TryHold(world, hand, hand.place + back - Vector{0, kBelow, 0}, back * (turn == 0 ? -1 : -kFarther)))
      return true;
  }
  return false;
}

Vector LedgeHands::Middle() const { return (Place(kLeft) + Place(kRight)) * 0.5f; }

bool LedgeHands::Grab(const SolidWorld& world, const Vector& left, const Vector& right) {
  const Vector way = right - left;
  const float away = std::atan2(way[0], way[2]) - kPi / 2;
  m_hands = {Hand{left, away, 0}, Hand{right, away, 0}};
  return FindHold(world, m_hands[kLeft]) && FindHold(world, m_hands[kRight]);
}

// GrabTest and DoProbe
bool LedgeHands::GrabAbove(const SolidWorld& world, const Vector& body, float yaw) {
  constexpr float kAside = 0.3f, kAbove = 0.3f, kAhead = 0.5f;
  for (const Side side : {kLeft, kRight}) {
    const Vector start = body + Turn({side == kLeft ? -kAside : kAside, kAbove, 0}, yaw);
    if (!TryHold(world, m_hands[side], start, Turn({0, 0, -kAhead}, yaw)))
      return false;
  }
  return true;
}

bool LedgeHands::Hold(const SolidWorld& world) const {
  return std::all_of(m_hands.begin(), m_hands.end(), [&](const Hand& hand) { return IsHold(world, hand.place); });
}

// CShimmyProbe::Move
bool LedgeHands::Move(const SolidWorld& world, Side side, float distance, const Vector& body, float yaw) {
  constexpr float kLongestReach = 1, kSharpest = 80 * kPi / 180, kClose = 0.4f, kOwnSide = 0.05f;
  const Hand before = m_hands[side];
  const float apart = Length(Place(kLeft) - Place(kRight));
  const Vector wanted = before.place + Turn({distance, 0, 0}, before.away);
  Hand next{wanted, before.away, before.object};
  const float reach = Length(body - wanted);
  if (reach >= kLongestReach && reach >= Length(body - before.place))
    return false;
  // His hands do not cross.
  const float aside = Turn(wanted - body, -yaw)[0];
  if (side == kLeft ? aside > -kOwnSide : aside < kOwnSide)
    return false;
  if (!FindHold(world, next))
    return false;
  // Around a sharp corner only if his hands stay close to each other
  const bool isCloser = side == kLeft ? distance >= 0 : distance <= 0;
  if (!isCloser && apart >= kClose && std::fabs(std::remainder(next.away - before.away, 2 * kPi)) >= kSharpest)
    return false;
  m_hands[side] = next;
  return true;
}

void LedgeHands::Carry(const Matrix& change) {
  for (Hand& hand : m_hands) {
    const Vector away = Transform(change, hand.place + Turn({0, 0, 1}, hand.away));
    hand.place = Transform(change, hand.place);
    hand.away = std::atan2(away[0] - hand.place[0], away[2] - hand.place[2]);
  }
}

// OrientPlayerOnLedge
float LedgeHands::Yaw(float yaw) const {
  constexpr float kShortest = 0.1f;
  const Vector way = Place(kRight) - Place(kLeft);
  return Length(way) < kShortest ? yaw : std::remainder(std::atan2(way[0], way[2]) - kPi / 2, 2 * kPi);
}

} // namespace vexxed
