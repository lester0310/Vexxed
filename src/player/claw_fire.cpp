#include "claw_fire.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kStep = 1.0f / 60;
constexpr float kPi = 3.14159265f;

Vector Forward(float yaw) { return {-std::sin(yaw), 0, -std::cos(yaw)}; }

// How far this point is from the way of a ball
float DistanceToWay(const Vector& point, const Vector& from, const Vector& way) {
  const float length = Dot(way, way);
  const float part = length > 0 ? std::clamp(Dot(point - from, way) / length, 0.0f, 1.0f) : 0;
  return Length(point - (from + way * part));
}
} // namespace

void ClawFire::Light() {
  m_lastTargets.clear();
  m_used = m_pause = 0;
}

int ClawFire::Burn(int power, float seconds) {
  constexpr float kPerSecond = 25;
  m_used += seconds * kPerSecond;
  const float whole = std::floor(m_used);
  m_used -= whole;
  const int left = std::max(power - static_cast<int>(whole), 0);
  if (left == 0)
    m_aimTime = 0;
  return left;
}

// CTargetSearch: the nearest one in front of him, but rather one that was not a target lately
std::size_t ClawFire::FindTarget(const Vector& position, float yaw, std::span<const Target> targets) {
  constexpr float kFar = 40, kAside = 40 * kPi / 180;
  constexpr std::size_t kRemembered = 10;
  const Target* fresh = nullptr;
  const Target* recent = nullptr;
  const auto distance = [&](const Target* target) { return target ? Length(target->position - position) : kFar; };
  for (const Target& target : targets) {
    const Vector way = target.position - position;
    const float aside = std::remainder(std::atan2(-way[0], -way[2]) - yaw, 2 * kPi), up = std::atan2(way[1], std::hypot(way[0], way[2]));
    if (std::fabs(aside) >= kAside || std::fabs(up) > kAside)
      continue;
    const bool isRecent = std::find(m_lastTargets.begin(), m_lastTargets.end(), target.creature) != m_lastTargets.end();
    const Target*& best = isRecent ? recent : fresh;
    if (distance(&target) < distance(best))
      best = &target;
  }
  if (!fresh)
    return recent ? recent->creature : kNone;
  if (m_lastTargets.size() == kRemembered)
    m_lastTargets.erase(m_lastTargets.begin());
  m_lastTargets.push_back(fresh->creature);
  return fresh->creature;
}

// LaunchFireBall
bool ClawFire::Throw(int power, const Vector& position, float yaw, std::span<const Target> targets) {
  constexpr float kSpeed = 20, kPause = 0.25f, kHigher = 0.3f, kLeft = 0.3f;
  if (m_pause > 0 || power < kCost)
    return false;
  m_pause = kPause;
  Ball& ball = m_balls.emplace_back();
  ball.target = FindTarget(position, yaw, targets);
  ball.velocity = Forward(yaw) * kSpeed;
  constexpr float kPoints = 0.5f, kAhead = 10;
  const auto target = std::find_if(targets.begin(), targets.end(), [&](const Target& one) { return one.creature == ball.target; });
  m_aim = target != targets.end() ? target->position : position + Forward(yaw) * kAhead;
  m_aimTime = kPoints;
  const Vector right = {std::cos(yaw), 0, -std::sin(yaw)};
  ball.position = position + right * -kLeft + Vector{0, kHigher, 0};
  return true;
}

std::optional<Vector> ClawFire::Aim(const Vector& position, float yaw) const {
  constexpr float kAside = kPi / 3;
  const Vector way = m_aim - position;
  if (m_aimTime <= 0 || std::fabs(std::remainder(std::atan2(-way[0], -way[2]) - yaw, 2 * kPi)) > kAside)
    return std::nullopt;
  return m_aim;
}

// CTracker::Update: straight to its target, in a small spiral
std::optional<ClawFire::Event> ClawFire::Step(Ball& ball, const SolidWorld& world, std::span<const Target> targets) const {
  constexpr float kLasts = 4, kTurn = 4 * kPi, kAbove = 0.3f, kWaveUp = 2, kWaveAside = 1;
  ball.age += kStep;
  if (ball.age >= kLasts)
    return Event{ball, kNone, true};
  const auto target = std::find_if(targets.begin(), targets.end(), [&](const Target& one) { return one.creature == ball.target; });
  if (target != targets.end())
    ball.velocity = Direction(target->position + Vector{0, kAbove, 0} - ball.position, Direction(ball.velocity, {0, 0, 1})) * Length(ball.velocity);
  Vector way = ball.velocity * kStep;
  if (const Vector level = {ball.velocity[0], 0, ball.velocity[2]}; Length(level) > 0.001f) {
    const float angle = kTurn * ball.age;
    way = way + Vector{0, std::cos(angle) * kWaveUp * kStep, 0} + Cross(Direction(level, {}), {0, 1, 0}) * (std::sin(angle) * kWaveAside * kStep);
  }
  const auto wall = world.FindHit(ball.position, way, kRadius);
  if (wall)
    way = way * wall->fraction;
  for (const Target& one : targets)
    if (DistanceToWay(one.middle, ball.position, way) <= kRadius + one.radius) {
      ball.position = ball.position + way;
      return Event{ball, one.creature};
    }
  ball.position = ball.position + way;
  return wall ? std::optional(Event{ball}) : std::nullopt;
}

const std::vector<ClawFire::Event>& ClawFire::Update(float seconds, const SolidWorld& world, std::span<const Target> targets) {
  m_events.clear();
  m_pause = std::max(m_pause - seconds, 0.0f);
  m_aimTime = std::max(m_aimTime - seconds, 0.0f);
  m_waiting = m_balls.empty() ? 0 : m_waiting + seconds;
  while (m_waiting >= kStep) {
    m_waiting -= kStep;
    std::erase_if(m_balls, [&](Ball& ball) {
      const auto event = Step(ball, world, targets);
      if (event)
        m_events.push_back(*event);
      return event.has_value();
    });
  }
  return m_events;
}

} // namespace vexxed
