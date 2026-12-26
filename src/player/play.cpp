#include "play.hpp"

#include <cmath>

namespace vexxed {

using namespace vector_math;

Play::Play(const Vector& position, float yaw, float lowest) : m_start(position), m_startYaw(yaw), m_lowest(lowest) { Restart(); }

void Play::Restart() {
  m_vexx = {};
  m_vexx.position = m_start;
  m_vexx.yaw = m_startYaw;
  m_camera.Start(m_start, m_startYaw);
  m_last = Now();
  m_waiting = 0;
  m_jump = m_attack = false;
  m_degreesRight = m_degreesUp = 0;
}

void Play::Carry(const Matrix& change) {
  const Vector ahead = {std::sin(m_vexx.yaw), 0, std::cos(m_vexx.yaw)};
  const float x = Dot({change[0][0], change[0][1], change[0][2]}, ahead), z = Dot({change[2][0], change[2][1], change[2][2]}, ahead);
  const float turned = x == 0 && z == 0 ? 0 : std::remainder(std::atan2(x, z) - m_vexx.yaw, 2 * 3.14159265f);
  for (Vector* const position : {&m_vexx.position, &m_last.position}) {
    // His soles stand on the ground, and not his middle.
    const Vector up = {0, Vexx::kSole, 0};
    *position = Transform(change, *position - up) + up;
  }
  m_vexx.yaw += turned;
  m_last.yaw += turned;
}

void Play::Update(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls,
                  const FollowControls& camera, float seconds) {
  m_waiting += seconds;
  m_changes.clear();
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
    m_camera.Step(world, m_vexx.position, m_vexx.velocity, {camera.turnRight, camera.turnUp, m_degreesRight, m_degreesUp});
    m_jump = m_attack = false;
    m_degreesRight = m_degreesUp = 0;
    if (m_vexx.position[1] < m_lowest)
      Restart();
  }
}

Play::Moment Play::Now() const { return {m_vexx.position, m_camera.eye, m_camera.lookAt, m_vexx.yaw, m_vexx.lean}; }

Play::Moment Play::Between() const {
  const Moment now = Now();
  const float amount = m_waiting / Vexx::kStep;
  const auto blend = [&](const Vector& from, const Vector& to) { return from + (to - from) * amount; };
  return {blend(m_last.position, now.position), blend(m_last.eye, now.eye), blend(m_last.lookAt, now.lookAt),
          m_last.yaw + std::remainder(now.yaw - m_last.yaw, 2 * 3.14159265f) * amount,
          m_last.lean + (now.lean - m_last.lean) * amount};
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
  // He leans around the middle of his body, which is this much higher than the origin of the model.
  const Matrix leaning = {{{1, 0, 0, 0}, {0, lc, -ls, -Vexx::kSole * lc}, {0, ls, lc, -Vexx::kSole * ls}}};
  return Multiply({{{c, 0, s, x}, {0, 1, 0, y}, {-s, 0, c, z}}}, leaning);
}

Matrix Play::View() const {
  const Moment moment = Between();
  return LookFrom(moment.eye, moment.lookAt);
}

} // namespace vexxed
