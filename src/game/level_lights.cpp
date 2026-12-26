#include "level_lights.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace vexxed {
namespace {

using Color = std::array<float, 3>;

// Makes the largest part 1 if it is above that. Returns by how much.
float Limit(Color& color) {
  const float most = *std::max_element(color.begin(), color.end());
  if (most <= 1)
    return 1;
  for (float& part : color)
    part /= most;
  return 1 / most;
}

std::array<std::uint8_t, 3> Bytes(const Color& color) {
  std::array<std::uint8_t, 3> bytes{};
  for (std::size_t i = 0; i < 3; ++i)
    bytes[i] = static_cast<std::uint8_t>(std::clamp(color[i], 0.0f, 1.0f) * 255);
  return bytes;
}

Color Times(const LevelLight& light, float factor) {
  Color color = light.color;
  for (float& part : color)
    part *= light.strength * factor;
  return color;
}

} // namespace

std::optional<LevelLight> LevelLight::OfKind(std::string_view code) {
  constexpr struct {
    std::string_view code;
    Kind kind;
    bool isDynamic;
  } kKinds[] = {{"Static Light Sun", Kind::Sun, false},
                {"Static Light Point", Kind::Point, false},
                {"Dynamic Light Point", Kind::Point, true},
                {"Dynamic Light Directional", Kind::Directional, true}};
  for (const auto& known : kKinds) {
    if (known.code != code)
      continue;
    LevelLight light;
    light.kind = known.kind;
    light.isDynamic = known.isDynamic;
    return light;
  }
  return std::nullopt;
}

// CLight::ParseProperty
void LevelLight::Apply(const TextPart& settings) {
  for (const TextPart& part : settings.parts) {
    const double number = part.Number();
    if (part.numbers.empty() || !std::isfinite(number) || std::fabs(number) > 4294967295.0)
      continue;
    const auto bits = static_cast<std::uint32_t>(static_cast<std::int64_t>(number));
    if (part.name == "lightintensity")
      strength = static_cast<float>(number);
    else if (part.name == "suntype")
      hasPlace = bits != 0;
    else if (part.name == "lightcolor")
      for (std::size_t i = 0; i < 3; ++i)
        color[i] = static_cast<float>(bits >> (8 * i) & 255) / 255;
    else if (part.name == "dynamiconly" && bits != 0) { // whatever kind it was
      kind = Kind::Point;
      isDynamic = false;
      isForCharacters = true;
    }
  }
}

float LevelLight::Get(int channel) const {
  switch (channel) {
    case kStrength: return strength;
    case kRed:
    case kGray: return color[0];
    case kGreen: return color[1];
    case kBlue: return color[2];
    default: return 0;
  }
}

void LevelLight::Set(int channel, float value) {
  switch (channel) {
    case kStrength: strength = value; break;
    case kRed: color[0] = value; break;
    case kGreen: color[1] = value; break;
    case kBlue: color[2] = value; break;
    case kGray: color = {value, value, value}; break;
    default: break;
  }
}

float* LevelTuning::Find(int channel) {
  switch (channel) {
    case kRed: return &color[0];
    case kGreen: return &color[1];
    case kBlue: return &color[2];
    case kBrightness: return &brightness;
    case kLeastLight: return &leastLight;
    case kWorld: return &world;
    case kObject: return &object;
    case kCharacterLights: return &characterLights;
    case kObjectLights: return &objectLights;
    default: return nullptr;
  }
}

float LevelTuning::Get(int channel) const {
  LevelTuning copy = *this;
  const float* value = copy.Find(channel);
  return value ? *value : 0;
}

void LevelTuning::Set(int channel, float value) {
  if (float* old = Find(channel))
    *old = value;
}

// The chip mixes seven lines for each one of the television picture, with weights that have a sum of 64. VIDEO_PageFlip
// makes them larger, and drops what comes after the point.
float LevelTuning::Factor() const {
  int sum = 0;
  for (const int weight : {4, 8, 12, 16, 12, 8, 4})
    sum += static_cast<int>(static_cast<float>(weight) * std::clamp(brightness, 0.0f, 4.0f));
  return static_cast<float>(sum) / 64;
}

void LevelLights::Add(const LevelLight& light, const Vector& position, float size, bool isOn) {
  m_hasLights = true;
  if (isOn && m_lights.size() < std::numeric_limits<std::uint8_t>::max())
    m_lights.push_back({light, position, std::fabs(size) / 2});
}

// CLightManager::GetPointLightsNearPoint. With more than four, the original adds similar lights together. No level has
// that many, so this only keeps the nearest.
LevelLights::Chosen LevelLights::Choose(LitKind kind, const Vector& point) const {
  using namespace vector_math;
  Chosen chosen;
  if (kind == LitKind::None)
    return chosen;
  std::array<float, kMost> distances{};
  for (std::size_t i = 0; i < m_lights.size(); ++i) {
    const auto& [light, position, reach] = m_lights[i];
    if ((kind == LitKind::World && !light.isDynamic) || (light.isForCharacters && kind != LitKind::Character))
      continue;
    float distance = std::numeric_limits<float>::max(); // of what is endlessly far away
    if (light.kind == LevelLight::Kind::Point || (light.kind == LevelLight::Kind::Sun && light.hasPlace)) {
      distance = kind == LitKind::World ? 0 : Length(position - point);
      if (reach <= 0 || (kind != LitKind::World && light.kind == LevelLight::Kind::Point && distance >= reach))
        continue;
    }
    std::size_t place = chosen.count;
    if (chosen.count < kMost)
      ++chosen.count;
    else if (distance < distances[kMost - 1])
      place = kMost - 1;
    else
      continue;
    for (; place > 0 && distance < distances[place - 1]; --place) {
      distances[place] = distances[place - 1];
      chosen.numbers[place] = chosen.numbers[place - 1];
    }
    distances[place] = distance;
    chosen.numbers[place] = static_cast<std::uint8_t>(i);
  }
  return chosen;
}

// CPS2MaterialManager::BuildLights
LevelLights::ForChip LevelLights::Get(LitKind kind, std::size_t number) const {
  using namespace vector_math;
  constexpr float kFar = 1000, kBrighter = 0.57f;
  const auto& [light, position, reach] = m_lights[number];
  const bool isFar = light.kind == LevelLight::Kind::Directional || (light.kind == LevelLight::Kind::Sun && !light.hasPlace);
  const float factor = kind == LitKind::Character ? m_tuning.characterLights : kind == LitKind::Object ? m_tuning.objectLights : 1;
  Color color = Times(light, factor / 2);
  const float constant = Limit(color) * kBrighter;
  const float fading = light.kind == LevelLight::Kind::Point ? 19 / reach : 0; // a 20th is left at the end
  // The original also adds the place of the object, which makes no difference that can be seen.
  return {isFar ? position * kFar : position, Bytes(color), constant, constant * fading};
}

// CLightManager::GetPrimaryLightNearPoint
std::optional<Vector> LevelLights::ShadowSource(const Vector& point) const {
  using namespace vector_math;
  if (!m_hasLights)
    return std::nullopt;
  constexpr float kFar = 100;
  Vector sum{};
  float total = 0;
  for (const auto& [light, position, reach] : m_lights) {
    float weight = (light.color[0] + light.color[1] + light.color[2]) * light.strength;
    if (light.kind == LevelLight::Kind::Point) {
      const Vector away = position - point;
      const float distance = std::max(Dot(away, away) - 1, 0.0f);
      if (reach <= 0 || distance >= reach * reach)
        continue;
      const float t = 1 - distance / (reach * reach);
      weight *= (((14.222f * t - 23.1111f) * t + 8.8888f) * t + 1) * t;
    }
    if (weight <= 0)
      continue;
    sum = sum + (light.kind == LevelLight::Kind::Directional ? position * kFar + point : position) * weight;
    total += weight;
  }
  return total > 0 ? sum * (1 / total) : Vector{0, 100, 0};
}

// CPS2MaterialManager::ActivateLights
std::array<std::uint8_t, 3> LevelLights::Ambient(LitKind kind) const {
  constexpr float kFactor = 0.38f;
  const float least = kind == LitKind::World ? m_tuning.world : m_tuning.object;
  Color color = m_tuning.color;
  Limit(color);
  for (float& part : color)
    part = (part * kFactor + least) * kFactor;
  return Bytes(color);
}

} // namespace vexxed
