#include "water_warp.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vexxed {

void WaterWarp::Handle(const LinkParameters& values) {
  const std::uint32_t actions = values.Bits("a");
  if ((actions & 1) != 0) {
    const std::uint32_t color = values.Bits("c");
    for (std::size_t i = 0; i < 3; ++i)
      m_color[i] = static_cast<float>(color >> (8 * i) & 255) / 255;
    // `rs` and `ws` are the speeds, but the original sets them after it has used them: they change nothing.
    if (!m_isOn)
      Start();
    m_isOn = true;
  } else if ((actions & 2) != 0) {
    m_isOn = false;
  }
}

void WaterWarp::Start() {
  constexpr float kPi = 3.14159265f, kSpeed = 0.5f;
  const auto between = [this](float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_random); };
  for (Wave& wave : m_waves) {
    const float turn = between(0, kPi);
    wave.limit = between(kFarthest / 2, kFarthest);
    wave.angle = between(-turn, turn);
    wave.turning = between(-turn, turn) * kSpeed;
    wave.offset = between(-wave.limit, wave.limit);
    wave.speed = between(-wave.limit, wave.limit) * kSpeed;
  }
}

void WaterWarp::Update(float seconds) {
  if (!m_isOn)
    return;
  for (Wave& wave : m_waves) {
    wave.angle = std::remainder(wave.angle + wave.turning * seconds, 2 * 3.14159265f);
    wave.offset += wave.speed * seconds;
    if (std::fabs(wave.offset) >= wave.limit) {
      wave.offset = std::copysign(wave.limit, wave.offset);
      wave.speed = -std::copysign(wave.speed, wave.offset);
    }
  }
}

std::array<float, 2> WaterWarp::PartAt(std::size_t row, std::size_t column) const {
  const Wave& wave = m_waves[row * kSide + column];
  const auto at = [](std::size_t i) { return kFarthest + (1 - 2 * kFarthest) * static_cast<float>(i) / static_cast<float>(kSide - 1); };
  return {at(column) + std::cos(wave.angle) * wave.offset, at(row) + std::sin(wave.angle) * wave.offset};
}

} // namespace vexxed
