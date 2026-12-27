// How Vexx presses his back against a wall, moves along it, and looks around its corner. It follows ShouldGoToWallSneak, WallSneakMode and
// the WallSneak functions in PlayerObject.cpp of Vexx Decompiled.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

namespace {

// IsBlockedByWall
std::optional<Hit> FindWall(const SolidWorld& world, const Vector& from, const Vector& way) {
  auto hit = world.FindHit(from + Vector{0, kHead, 0}, way, 0);
  return hit && IsWall(*hit) ? hit : std::nullopt;
}

Vector Flat(const Vector& v) { return Direction({v[0], 0, v[2]}, {}); }

} // namespace

bool Vexx::StartSneaking(const SolidWorld& world) {
  constexpr float kStraight = 10 * kRadians, kReach = 0.75f, kLeast = 75 * kRadians;
  const bool walks = action == Action::Idle || action == Action::Move || action == Action::Crouch || action == Action::CrouchedSkid;
  if (!walks || !m_wall || m_wall->isPushable || !m_isPushed || IsStone() || (m_wall->kinds & CollisionMesh::Face::kNoWallGrab) != 0 ||
      -Dot(Forward(), Flat(m_wall->normal)) < std::cos(kStraight))
    return false;
  const auto wall = FindWall(world, position, Forward() * kReach);
  if (!wall || -Dot(Forward(), Flat(wall->normal)) < std::cos(kLeast))
    return false;
  m_sneakWall = wall->normal;
  yaw = YawOf(m_sneakWall);
  velocity = {};
  Change(Action::WallSneak);
  return true;
}

// WallSneakMode: straight to the wall he stays, to its side he moves along it, and else he leaves it.
Vexx::Action Vexx::WantedSneak() const {
  constexpr float kStays = 45 * kRadians, kMoves = 75 * kRadians;
  if (!m_isPushed)
    return Action::Idle;
  const Vector wanted = ForwardOf(m_wantedYaw);
  const float angle = std::acos(std::clamp(-Dot(wanted, m_sneakWall), -1.0f, 1.0f));
  if (angle < kStays)
    return Action::WallSneak;
  if (angle > kMoves)
    return Action::Idle;
  return Dot(wanted, RightOf(yaw)) < 0 ? Action::WallSneakLeft : Action::WallSneakRight;
}

void Vexx::Sneak(const VexxSettings& settings, const SolidWorld& world) {
  constexpr float kIdleReach = 0.75f, kMoveReach = 2, kPeekReach = 1.5f, kAhead = 0.5f, kNextTo = 0.1f, kCorner = 45 * kRadians;
  velocity = {};
  const Action wanted = WantedSneak();
  if (action == Action::WallSneak) {
    const Vector way = wanted == Action::WallSneakLeft ? RightOf(yaw) * -1 : wanted == Action::WallSneakRight ? RightOf(yaw) : Vector{};
    if (wanted != Action::WallSneak && !world.FindHit(position, way, 0))
      Change(wanted);
    else if (!FindWall(world, position, Forward() * -kIdleReach))
      Change(Action::Idle);
    return;
  }
  if (action == Action::WallPeekLeft || action == Action::WallPeekRight) {
    const auto wall = FindWall(world, position, Forward() * -kPeekReach);
    if (!wall)
      return Change(Action::Idle);
    m_sneakWall = wall->normal;
    const Action next = WantedSneak();
    const Action same = action == Action::WallPeekLeft ? Action::WallSneakLeft : Action::WallSneakRight;
    if (next == Action::Idle)
      Change(Action::WallSneak);
    else if (next != same)
      Change(next);
    return;
  }
  const bool toLeft = action == Action::WallSneakLeft;
  const Vector up = {0, 1, 0}, normal = {m_sneakWall[0], 0, m_sneakWall[2]};
  const Vector along = Direction(toLeft ? Cross(up, normal) : Cross(up, normal) * -1, RightOf(yaw) * (toLeft ? -1.0f : 1.0f));
  const auto wall = FindWall(world, position + along * kNextTo, Forward() * -kMoveReach);
  if (!wall)
    return Change(Action::Idle);
  m_sneakWall = wall->normal;
  if (const auto ahead = FindWall(world, position, along * kAhead)) {
    if (Dot(m_sneakWall, ahead->normal) < std::cos(kCorner))
      return Change(Action::WallSneak);
  } else if (!FindWall(world, position + along * kAhead, Forward() * -1)) {
    return Change(toLeft ? Action::WallPeekLeft : Action::WallPeekRight);
  }
  const float turn = settings.turnSpeed * kRadians * kStep;
  yaw = ModAngle(yaw + std::clamp(ModAngle(YawOf(m_sneakWall) - yaw), -turn, turn));
  if (const Action next = WantedSneak(); next != action)
    return Change(next);
  // His animation moves him.
  const auto& way = toLeft ? settings.ledge.sneakLeft : settings.ledge.sneakRight;
  const float time = ClipTime(settings, toLeft ? Clip::WallSneakLeft : Clip::WallSneakRight);
  const float now = std::fmod(m_actionTime, time) / time;
  velocity = along * (std::fabs(At(way, now) - At(way, now - kStep / time)) / kStep);
}

} // namespace vexxed
