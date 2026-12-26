#include "screen_shake.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kMostWay = 0.5f;
}

void ScreenShakes::Start(const LinkParameters& values, const Vector& position, const Random& random) {
  const auto number = [&](const char* name, double other) { return static_cast<float>(values.Number(name, other)); };
  const std::uint32_t directions = values.Bits("shakedirections");
  Shake shake;
  shake.isRound = values.Integer("shaketype") == 1;
  for (Axis* axis : {&shake.right, &shake.up})
    axis->limit = random(0, kMostWay);
  shake.right.isUsed = (directions & 1) != 0;
  shake.up.isUsed = (directions & 2) != 0;
  shake.time = number("time", 1);
  shake.frequency = number("freq", 1);
  shake.strength = number("magnitude", 0.5);
  shake.edgeStrength = number("edgemagnitude", 0);
  shake.radius = number("radius", 0);
  shake.position = position;
  m_shakes.push_back(shake);
}

ScreenShakes::Shift ScreenShakes::Update(float seconds, const Vector& camera, const Random& random) {
  constexpr float kFrame = 1 / 60.0f, kPi = 3.14159265f;
  std::erase_if(m_shakes, [](const Shake& shake) { return shake.time >= 0 && shake.elapsed >= shake.time; });
  Shift all;
  for (Shake& shake : m_shakes) {
    Shift shift;
    if (shake.isRound) {
      const float turns = shake.elapsed * shake.frequency, angle = (turns - std::floor(turns)) * 4 * kPi;
      shift = {shake.right.isUsed ? std::sin(angle) / 4 : 0, shake.up.isUsed ? std::cos(angle) / 4 : 0};
    } else {
      const auto advance = [&](Axis& axis) {
        if (!axis.isUsed)
          return 0.0f;
        axis.now += axis.speed * shake.frequency * (seconds / kFrame);
        if (axis.speed > 0 ? axis.now > axis.limit : axis.now < -axis.limit) {
          axis.speed = -axis.speed;
          axis.limit = random(0, kMostWay);
        }
        return axis.now;
      };
      shift.right = advance(shake.right);
      shift.up = advance(shake.up);
    }
    float scale = shake.time > 0 ? 1 - shake.elapsed / shake.time : 1;
    shake.elapsed += seconds;
    if (shake.time >= 0 && shake.elapsed >= shake.time)
      continue;
    if (shake.radius != 0) {
      const Vector away = camera - shake.position;
      const float part = Dot(away, away) / (shake.radius * shake.radius); // the square of it, as in the original
      scale *= part <= 1 ? shake.strength + (shake.edgeStrength - shake.strength) * part : 0;
    } else {
      scale *= shake.strength;
    }
    all.right += shift.right * scale;
    all.up += shift.up * scale;
  }
  return all;
}

} // namespace vexxed
