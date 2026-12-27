#include "tilting.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kPi = 3.14159265f, kRadians = kPi / 180;
} // namespace

void TiltSettings::Apply(const TextPart& settings) {
  constexpr float kThousand = 1000, kSpring = 636.61975f;
  constexpr const char* kAxes[] = {"x", "y", "z"};
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const auto read = [&](const char* name, Vector& values, float unit) {
      const TextPart* part = settings.Find((std::string(name) + kAxes[axis]).c_str());
      if (const double number = part ? part->Number() : 0; part && std::isfinite(number))
        values[axis] = static_cast<float>(number) * unit;
    };
    read("spini", inertia, kThousand);
    read("spinmaxs", mostSpeed, kRadians);
    read("spinft", friction, kThousand);
    read("spinst", spring, kSpring);
    read("spinmin", least, kRadians);
    read("spinmax", most, kRadians);
    read("spince", bounce, 1);
    if (mostSpeed[axis] <= 0)
      mostSpeed[axis] = 2 * kPi;
  }
}

// CActor::ResolveCollisionToSpinningObject
void Tilter::Hit(float mass, const Vector& levers, float speed) {
  const Vector& inertia = m_settings->inertia;
  const float surface = Dot(m_speed, levers);
  if (speed * surface > 0 && std::fabs(speed) < std::fabs(surface)) // it already moves away faster
    return;
  float ratio = 0;
  for (std::size_t axis = 0; axis < 3; ++axis)
    if (inertia[axis] > 0)
      ratio += mass * levers[axis] * levers[axis] / inertia[axis];
  const float after = (speed * (ratio - 1) + 2 * surface) / (ratio + 1);
  for (std::size_t axis = 0; axis < 3; ++axis)
    if (inertia[axis] > 0)
      m_speed[axis] += mass * levers[axis] / inertia[axis] * (speed - after);
}

// CAngularPhysics::Update. TODO: a spring below 0, which pushes away; no level has one.
Vector Tilter::Update(const Vector& degrees, const Vector& torque, float seconds) {
  const TiltSettings& settings = *m_settings;
  Vector turn{};
  for (std::size_t axis = 0; axis < 3; ++axis) {
    if (settings.inertia[axis] <= 0)
      continue;
    float& speed = m_speed[axis];
    const float angle = std::remainder(degrees[axis] * kRadians, 2 * kPi), least = -settings.least[axis], most = settings.most[axis];
    speed += (torque[axis] - std::max(settings.spring[axis], 0.0f) * angle) * seconds / settings.inertia[axis];
    const float slower = settings.friction[axis] * seconds / settings.inertia[axis];
    speed = speed < 0 ? std::min(speed + slower, 0.0f) : std::max(speed - slower, 0.0f);
    // At an end it bounces, unless it is on its way back.
    if ((least != 0 || most != 0) && ((speed < 0 && angle < least) || (speed > 0 && angle > most)))
      speed *= -settings.bounce[axis];
    speed = std::clamp(speed, -settings.mostSpeed[axis], settings.mostSpeed[axis]);
    turn[axis] = speed * seconds / kRadians;
  }
  return turn;
}

bool Tilter::IsAtRest(const Vector& degrees) const {
  constexpr float kStill = 0.002f, kLevel = 0.05f; // radians a second, degrees
  for (std::size_t axis = 0; axis < 3; ++axis)
    if (m_settings->inertia[axis] > 0 &&
        (std::fabs(m_speed[axis]) > kStill || (m_settings->spring[axis] > 0 && std::fabs(std::remainder(degrees[axis], 360.0f)) > kLevel)))
      return false;
  return true;
}

Vector Tilter::DegreesPerSecond() const { return m_speed * (1 / kRadians); }

} // namespace vexxed
