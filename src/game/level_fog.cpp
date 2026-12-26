#include "level_fog.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vexxed {

// CFog::ParseProperty
void LevelFog::Apply(const TextPart& settings) {
  for (const TextPart& part : settings.parts) {
    const double number = part.Number();
    if (part.numbers.empty() || !std::isfinite(number) || std::fabs(number) > 4294967295.0)
      continue;
    const auto bits = static_cast<std::uint32_t>(static_cast<std::int64_t>(number));
    if (part.name == "f_f")
      flags = bits;
    else if (part.name == "f_t")
      thickness = static_cast<float>(number);
    else if (part.name == "f_bd")
      nearest = static_cast<float>(number);
    else if (part.name == "f_ed")
      farthest = static_cast<float>(number);
    else if (part.name == "f_c")
      for (std::size_t i = 0; i < 3; ++i)
        color[i] = static_cast<float>(bits >> (8 * i) & 255) / 255;
  }
}

float LevelFog::Get(int channel) const {
  switch (channel) {
    case kThickness: return thickness;
    case kNearest: return nearest;
    case kFarthest: return farthest;
    case kRed:
    case kGray: return color[0];
    case kGreen: return color[1];
    case kBlue: return color[2];
    default: return 0;
  }
}

void LevelFog::Set(int channel, float value) {
  const float part = std::clamp(value, 0.0f, 1.0f); // of the colour
  switch (channel) {
    case kThickness: thickness = value; break;
    case kNearest: nearest = value; break;
    case kFarthest: farthest = value; break;
    case kRed: color[0] = part; break;
    case kGreen: color[1] = part; break;
    case kBlue: color[2] = part; break;
    case kGray: color = {part, part, part}; break;
    default: break;
  }
}

// The original moves the end away for thin fog, and does it twice: CFog::ApplyDistanceFogSettings, and then
// CPS2FogManager::SetRange, where the start is also lost from the sum. So the end is not the one in the files.
LevelFog::Range LevelFog::ForChip() const {
  constexpr float kThinnest = 0.01f, kNowhere = 100000;
  float density = std::clamp(thickness, 0.0f, 1.0f), end = farthest;
  if (density != 1 && density >= kThinnest) {
    density = thickness;
    if (thickness > kThinnest)
      end = nearest + (farthest - nearest) / thickness;
  }
  return {nearest, density <= kThinnest ? kNowhere : (end - nearest) / density};
}

float LevelFog::Range::Strength(float distance) const {
  return end == start ? 0 : std::clamp((distance - start) / (end - start), 0.0f, 1.0f);
}

std::array<std::uint8_t, 3> LevelFog::Bytes() const {
  std::array<std::uint8_t, 3> bytes{};
  for (std::size_t i = 0; i < 3; ++i)
    bytes[i] = static_cast<std::uint8_t>(std::clamp(color[i] * 255.99f, 0.0f, 255.0f));
  return bytes;
}

} // namespace vexxed
