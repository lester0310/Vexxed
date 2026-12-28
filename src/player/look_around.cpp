#include "look_around.hpp"

#include "player/vexx.hpp"
#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

namespace {

// Up and down first, and then around him
Vector Turned(const Vector& v, float pitch, float yaw) {
  const float s = std::sin(pitch), c = std::cos(pitch);
  return vexx_body::Turned({v[0], v[1] * c - v[2] * s, v[1] * s + v[2] * c}, yaw);
}

} // namespace

void LookAround::Start(float yaw, const Vector& eye, const Vector& lookAt, int barSide, bool onWater) {
  *this = {};
  m_isOn = true;
  m_yaw = m_bodyYaw = yaw;
  m_eye = eye;
  m_barSide = barSide;
  m_onWater = onWater;
  m_lookAt = lookAt;
}

float LookAround::Step(const SolidWorld& world, const Vector& position, float yaw, const Turn& turn, const Limits& limits) {
  constexpr float kBlendTime = 0.5f;
  if (!m_isOn) {
    m_part = std::max(m_part - Vexx::kStep / kBlendTime, 0.0f);
    m_eye = m_eye + (position - m_position);
    m_lookAt = m_lookAt + (position - m_position);
    m_position = position;
    return yaw;
  }
  m_part = std::min(m_part + Vexx::kStep / kBlendTime, 1.0f);
  // CPlayerLookParameters. The lowest is from there; the highest is a number of its own in the code (85 deg).
  constexpr float kLowestOnBar = -80, kHighest = 85;
  m_yaw += yaw - m_bodyYaw; // the ground has turned him
  if (!m_isEnding) {
    m_yaw = ModAngle(m_yaw - (turn.right * limits.yawRate * Vexx::kStep + turn.degreesRight) * kRadians);
    m_pitch += (turn.up * limits.pitchRate * Vexx::kStep + turn.degreesUp) * kRadians;
  }
  m_pitch = std::clamp(m_pitch, (m_barSide != 0 ? kLowestOnBar : limits.pitchDown) * kRadians, kHighest * kRadians);
  if (m_barSide != 0 || m_onWater) { // MonkeyBarLook and FirstPersonWaterAdvance: his body turns directly with the view
    m_bodyYaw = m_yaw;
    Follow(world, position);
    if (m_isEnding)
      Stop();
    return m_yaw;
  }
  // His body begins to follow when the view is 5 degrees away, and goes on until it is there.
  constexpr float kBegins = 5 * kRadians, kSlowest = 15 * kRadians, kFastest = 180 * kRadians, kChange = 0.1f, kThere = kRadians;
  const float change = ModAngle(m_yaw - yaw);
  if (m_isTurning || std::fabs(change) >= kBegins || m_isEnding) {
    const float part = m_isEnding ? 1 : std::fabs(change) / (std::max(limits.yawMax, 1.0f) * kRadians);
    m_turnSpeed += (part * (kFastest - kSlowest) + kSlowest - m_turnSpeed) * kChange;
    const float step = m_turnSpeed * Vexx::kStep;
    m_isTurning = std::fabs(change) >= step;
    yaw = ModAngle(yaw + std::clamp(change, -step, step));
  }
  m_bodyYaw = yaw;
  Follow(world, position);
  if (m_isEnding && std::fabs(ModAngle(m_yaw - yaw)) < kThere)
    Stop();
  return yaw;
}

void LookAround::Follow(const SolidWorld& world, const Vector& position) {
  const float height = m_barSide != 0 ? 0.7f : 0.8f;
  constexpr float kBehind = 1.5f, kAside = 0.75f, kRadius = 0.2f, kFollows = 0.2f;
  const Vector aside = RightOf(m_yaw) * (m_barSide < 0 ? -kAside : kAside), head = position + Vector{0, height, 0};
  Vector eye = position + Turned({0, height, kBehind}, m_pitch, m_yaw) + aside;
  Vector lookAt = head + Turned({0, 0, -1}, m_pitch, m_yaw);
  // Where there is no room, he sees it with his own eyes.
  const bool isNarrow = world.FindHit(head, eye - head, kRadius) || world.FindWater(eye);
  if (isNarrow)
    eye = m_barSide != 0 ? head + aside : head;
  if (!isNarrow || m_barSide != 0)
    lookAt = lookAt + aside;
  const Vector moved = m_part > Vexx::kStep * 3 ? position - m_position : Vector{};
  m_position = position;
  m_eye = m_eye + (eye - m_eye) * kFollows + moved;
  m_lookAt = m_lookAt + (lookAt - m_lookAt) * kFollows + moved;
}

void LookAround::Blend(Vector& eye, Vector& lookAt) const {
  eye = eye + (m_eye - eye) * m_part;
  lookAt = lookAt + (m_lookAt - lookAt) * m_part;
}

} // namespace vexxed
