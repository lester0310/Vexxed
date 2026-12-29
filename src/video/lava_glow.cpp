#include "lava_glow.hpp"

#include "game/harm.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vexxed {
namespace {

bool g_isOn = false;

bool IsHot(const Hit& hit) {
  const auto* const material = hit.material;
  if (material == nullptr || material->damage <= 0)
    return false;
  const auto kind = static_cast<HarmKind>(material->damageKind);
  return kind == HarmKind::Lava || kind == HarmKind::Fire;
}

} // namespace

void SetLavaGlow(bool isOn) { g_isOn = isOn; }

std::optional<CharacterGlow> LavaGlow::Update(const SolidWorld& world, const Vector& vexx, float time) {
  using namespace vector_math;
  if (!g_isOn) {
    m_strength = 0;
    m_time = m_lookedAt = -1000;
    return std::nullopt;
  }
  constexpr float kEvery = 0.1f;                        // seconds; the lava does not run away
  constexpr float kAbove = 1, kDeepest = 10;            // of the lines that look for it, from his middle
  constexpr float kRings[] = {1, 2.5f, 4, 6};           // around him
  constexpr int kWays = 12;
  if (time < m_lookedAt || time - m_lookedAt >= kEvery) {
    m_lookedAt = time;
    Vector sum{};
    float total = 0;
    for (const float ring : kRings)
      for (int way = 0; way < kWays; ++way) {
        const float angle = static_cast<float>(way) * 6.2831853f / kWays;
        const Vector start = vexx + Vector{std::cos(angle) * ring, kAbove, std::sin(angle) * ring};
        const auto hit = world.FindHit(start, {0, -(kAbove + kDeepest), 0}, 0);
        if (!hit || !IsHot(*hit))
          continue;
        const Vector there = start + Vector{0, -(kAbove + kDeepest) * hit->fraction, 0} - vexx;
        const float weight = 1 / (1 + Dot(there, there) / 9);
        sum = sum + there * weight;
        total += weight;
      }
    m_wantedStrength = std::min(total / 3, 1.0f);
    if (total > 0) {
      // Not far away, so that the side towards it is clearly the brighter one, and always a little from below.
      const Vector middle = sum * (1 / total);
      const Vector side = {middle[0], 0, middle[2]};
      const float length = Length(side);
      m_wantedFrom = (length > 1.5f ? side * (1.5f / length) : side) + Vector{0, -0.6f, 0};
    }
  }
  // It changes softly. After a jump in time, such as a new place, at once.
  const float passed = time - m_time;
  const float step = passed < 0 || passed > 1 ? 1.0f : std::min(passed * 6, 1.0f);
  m_time = time;
  m_strength += (m_wantedStrength - m_strength) * step;
  m_from = m_from + (m_wantedFrom - m_from) * step;
  if (m_strength < 0.01f)
    return std::nullopt;
  const float flicker = 1 + 0.07f * std::sin(time * 11) + 0.05f * std::sin(time * 23.7f);
  const float strength = std::min(m_strength * flicker, 1.0f);
  const auto part = [&](float most) { return static_cast<std::uint8_t>(most * strength); };
  const auto less = [&](float most) { return static_cast<std::uint8_t>(255 - most * strength); };
  return CharacterGlow{vexx + m_from, {part(255), part(130), part(30)}, {255, less(36), less(80)}};
}

} // namespace vexxed
