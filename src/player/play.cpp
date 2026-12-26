#include "play.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;

Play::Play(const Vector& position, float yaw, float lowest) : m_start(position), m_startYaw(yaw), m_lowest(lowest) { Restart(); }

void Play::Restart() {
  m_vexx = {};
  m_vexx.position = m_start;
  m_vexx.yaw = m_startYaw;
  m_camera.Start(m_start, m_startYaw);
  m_last = Now();
  m_waiting = m_seconds = 0;
  m_carried = {};
  m_jump = m_attack = false;
  m_degreesRight = m_degreesUp = 0;
}

void Play::Put(const Vector& position, float yaw) {
  constexpr float kFar = 2;
  const Vector way = position - m_vexx.position;
  m_vexx.position = position;
  m_vexx.yaw = yaw;
  if (Length(way) > kFar) {
    m_camera.Start(position, yaw);
    m_last = Now();
    m_waiting = 0;
    m_carried = {};
  } else {
    m_last.position = m_last.position + way;
    m_last.yaw = yaw;
    m_camera.Carry(way);
    m_last.eye = m_last.eye + way;
    m_last.lookAt = m_last.lookAt + way;
  }
}

void Play::GoThrough(const Play& before, const Matrix& through, const Vector& middle, const Vector& front) {
  const auto turn = [&](const Vector& way) { return Transform(through, way) - Transform(through, {}); };
  const auto turnYaw = [&](float yaw) {
    const Vector ahead = turn({std::sin(yaw), 0, std::cos(yaw)});
    return std::atan2(ahead[0], ahead[2]);
  };
  Vector place = Transform(through, before.m_vexx.position);
  place[1] = std::max(place[1], m_start[1]); // the ground may be a little higher here
  m_vexx.position = place;
  m_vexx.yaw = turnYaw(before.m_vexx.yaw);
  m_vexx.velocity = turn(before.m_vexx.velocity);
  m_vexx.health = before.m_vexx.health;
  m_camera = before.m_camera;
  m_camera.GoThrough(through, middle, front);
  m_last = Now();
  m_waiting = 0;
  m_carried = {};
}

void Play::Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Hurt(settings, source, damage, thrown);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::JumpHigh(const VexxSettings& settings) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.JumpHigh(settings);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Celebrate() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Celebrate();
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Bounce(const VexxSettings& settings, bool isHigh) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Bounce(settings, isHigh);
  m_changesBetween.push_back({before, m_vexx.action, false});
}

void Play::Carry(const Matrix& change) {
  const Vector ahead = {std::sin(m_vexx.yaw), 0, std::cos(m_vexx.yaw)};
  const float x = Dot({change[0][0], change[0][1], change[0][2]}, ahead), z = Dot({change[2][0], change[2][1], change[2][2]}, ahead);
  const float turned = x == 0 && z == 0 ? 0 : std::remainder(std::atan2(x, z) - m_vexx.yaw, 2 * 3.14159265f);
  const Vector before = m_vexx.position;
  for (Vector* const position : {&m_vexx.position, &m_last.position}) {
    // His soles stand on the ground, and not his middle.
    const Vector up = {0, Vexx::kSole, 0};
    *position = Transform(change, *position - up) + up;
  }
  m_vexx.CarryHands(change);
  const Vector movement = m_vexx.position - before;
  m_carried = m_carried + movement;
  m_camera.Carry(movement);
  m_last.eye = m_last.eye + movement;
  m_last.lookAt = m_last.lookAt + movement;
  m_vexx.yaw += turned;
  m_last.yaw += turned;
}

void Play::Update(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls,
                  const FollowControls& camera, float seconds) {
  // The level moves after him, so this is from the frame before.
  m_vexx.carriedSpeed = m_seconds > 0 ? m_carried * (1 / m_seconds) : Vector{};
  m_carried = {};
  m_seconds = seconds;
  m_waiting += seconds;
  m_changes = std::move(m_changesBetween);
  m_changesBetween.clear();
  m_jump = m_jump || controls.jump;
  m_attack = m_attack || controls.attack;
  m_degreesRight += camera.degreesRight;
  m_degreesUp += camera.degreesUp;
  while (m_waiting >= Vexx::kStep) {
    m_waiting -= Vexx::kStep;
    m_last = Now();
    VexxControls now = controls;
    now.jump = m_jump;
    now.attack = m_attack;
    const Vexx::Action before = m_vexx.action;
    m_vexx.Step(settings, world, now, m_camera.Yaw());
    if (m_vexx.action != before)
      m_changes.push_back({before, m_vexx.action, m_vexx.onGround});
    m_camera.Step(world, m_vexx.CameraTarget(), m_vexx.velocity, {camera.turnRight, camera.turnUp, m_degreesRight, m_degreesUp},
                  m_vexx.IsUnderWater() ? std::optional(m_vexx.Ahead()) : std::nullopt, m_vexx.IsAtSurface(),
                  m_vexx.PullUpEnds(), m_vexx.ClimbedWall());
    m_jump = m_attack = false;
    m_degreesRight = m_degreesUp = 0;
    if (m_vexx.position[1] < m_lowest || m_vexx.hasDrowned || m_vexx.hasDied) {
      if (!m_isLastLife)
        Restart();
      m_hasDied = true;
    }
  }
}

Play::Moment Play::Now() const {
  return {m_vexx.position + Vector{0, m_vexx.bob, 0}, m_camera.eye, m_camera.lookAt, m_vexx.yaw, m_vexx.lean, m_vexx.bank};
}

Play::Moment Play::Between() const {
  const Moment now = Now();
  const float amount = m_waiting / Vexx::kStep;
  const auto blend = [&](const Vector& from, const Vector& to) { return from + (to - from) * amount; };
  return {blend(m_last.position, now.position), blend(m_last.eye, now.eye), blend(m_last.lookAt, now.lookAt),
          m_last.yaw + std::remainder(now.yaw - m_last.yaw, 2 * 3.14159265f) * amount,
          m_last.lean + (now.lean - m_last.lean) * amount, m_last.bank + (now.bank - m_last.bank) * amount};
}

bool Play::IsCameraInside() const {
  constexpr float kTooClose = 0.7f;
  return Length(m_camera.eye - m_vexx.position) < kTooClose;
}

Matrix Play::Place() const {
  const Moment moment = Between();
  const float s = std::sin(moment.yaw), c = std::cos(moment.yaw);
  const auto& [x, y, z] = moment.position;
  const float ls = std::sin(moment.lean), lc = std::cos(moment.lean);
  const float bs = std::sin(moment.bank), bc = std::cos(moment.bank);
  // He leans around the middle of his body, which is this much higher than the origin of the model. First to the side
  const Matrix leaning = {{{bc, -bs, 0, Vexx::kSole * bs},
                           {lc * bs, lc * bc, -ls, -Vexx::kSole * lc * bc},
                           {ls * bs, ls * bc, lc, -Vexx::kSole * ls * bc}}};
  const Matrix place = Multiply({{{c, 0, s, x}, {0, 1, 0, y}, {-s, 0, c, z}}}, leaning);
  const float size = m_vexx.Size(), up = Vexx::kSole * (1 - size);
  return size == 1 ? place : Multiply(place, {{{size, 0, 0, 0}, {0, size, 0, up}, {0, 0, size, 0}}});
}

Matrix Play::View() const {
  const Moment moment = Between();
  return LookFrom(moment.eye, moment.lookAt);
}

} // namespace vexxed
