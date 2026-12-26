#include "screen_flash.hpp"

#include <algorithm>

namespace vexxed {

float ScreenFlash::StrengthFrom(const Vector& camera) const {
  if (IsOver())
    return 0;
  float level = strength;
  if (elapsed < fadeIn)
    level *= elapsed / fadeIn;
  else if (elapsed > fadeIn + hold) // then fadeOut is above 0, or it would be over
    level *= 1 - (elapsed - fadeIn - hold) / fadeOut;
  if (radius > 0) {
    float distance = 0; // the square of it, as in the original
    for (std::size_t i = 0; i < 3; ++i)
      distance += (camera[i] - position[i]) * (camera[i] - position[i]);
    level *= std::max(1 - distance / (radius * radius), 0.0f);
  }
  return std::clamp(level, 0.0f, 1.0f);
}

void ScreenFlashes::Update(float seconds) {
  for (ScreenFlash& flash : m_flashes)
    flash.elapsed += seconds;
  std::erase_if(m_flashes, [](const ScreenFlash& flash) { return flash.IsOver(); });
}

} // namespace vexxed
