#include "scene/glow_part.hpp"

#include <cmath>
#include <utility>

namespace vexxed {

std::optional<CharacterGlow> GlowPart::Update(const SolidWorld& world, const ParticleEffects* effects, const Vector& vexx, float time) {
  const auto lava = m_lava.Update(world, vexx, time); // also if it is off, so that it forgets what was
  const float passed = time - std::exchange(m_time, time);
  if (!HasLavaGlow()) {
    m_vexx.Clear();
    m_time = -1000;
    return std::nullopt;
  }
  m_glows.clear();
  if (lava)
    m_glows.push_back(*lava);
  if (effects) {
    const auto& all = effects->Library().Effects(); // more can come while the game runs
    for (std::size_t i = m_looks.size(); i < all.size(); ++i)
      m_looks.push_back(FindEffectGlow(all[i].file));
    effects->World().FindShown(m_shown);
    for (const auto& [handle, effect, position] : m_shown) {
      const GlowLook* const look = m_looks[effect];
      if (look == nullptr)
        continue;
      m_glows.push_back({handle, position, *look});
      const float phase = static_cast<float>(handle % 97); // so that two torches do not flicker together
      m_glows.back().look.strength *= 1 + look->flicker * (0.6f * std::sin(time * 11 + phase) + 0.4f * std::sin(time * 23.7f + phase * 2));
    }
  }
  const CharacterGlow glow = m_vexx.Update(m_glows, vexx, passed);
  return glow.count > 0 ? std::optional(glow) : std::nullopt;
}

} // namespace vexxed
