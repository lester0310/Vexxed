#include "rumble.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

void Rumble::Start(const LinkParameters& values, const Vector& position, const Vector& vexx) {
  constexpr float kStartOfMotor = 0.07f; // seconds until it turns
  const auto read = [&](const char* name, float usual) {
    const double value = values.Number(name, usual);
    return std::isfinite(value) ? static_cast<float>(std::clamp(value, 0.0, 1e4)) : 0;
  };
  float strength = read("ints", 0);
  constexpr int kNearby = 0;
  if (const float radius = read("rad", 0), edge = read("emlt", 0); values.Integer("who") == kNearby && radius > 0) {
    const Vector way = position - vexx;
    const float part = 1 - Dot(way, way) / (radius * radius);
    if (part < 0)
      return;
    if (edge != 1)
      strength = (1 - edge) * part + edge; // the original forgets the strength here, too
  }
  constexpr float kIdle = 2, kAsleep = 5;
  strength = std::min(strength * std::clamp((kAsleep - m_idle) / (kAsleep - kIdle), 0.0f, 1.0f), 1.0f);
  if (strength <= 0 || strength < m_strength)
    return;
  if (m_strength <= 0)
    m_charge = m_untilStep = 0;
  m_strength = strength;
  m_left = read("time", 1) + kStartOfMotor;
  m_isOn = m_isPaused = false;
}

void Rumble::Handle(const LinkParameters& values) {
  enum Action { kKill = 2, kPause, kResume }; // 0 and 1 are only in the options, which the caller knows
  const int action = values.Integer("actn");
  if (action == kKill)
    Stop();
  else if (action == kPause || action == kResume)
    m_isPaused = action == kPause;
}

bool Rumble::Update(float seconds) {
  constexpr float kStep = 0.04f; // the original looks at it this often
  if (m_strength <= 0 || m_isPaused)
    return m_isOn = false;
  m_left -= seconds;
  for (m_untilStep -= seconds; m_untilStep <= 0; m_untilStep += kStep) {
    if (m_charge > 0)
      m_charge -= m_isOn ? 1 - m_strength : m_strength;
    else {
      m_isOn = !m_isOn;
      m_charge = 1;
    }
  }
  if (m_left <= 0) {
    Stop();
    m_isOn = false;
  }
  return m_isOn;
}

} // namespace vexxed
