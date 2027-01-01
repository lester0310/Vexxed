// Collects what shines in the level and lights Vexx with it: lava, and the particle effects that game/glow_lights.hpp knows.
#pragma once

#include "game/glow_lights.hpp"
#include "video/lava_glow.hpp"
#include "video/particle_effects.hpp"

#include <optional>
#include <vector>

namespace vexxed {

class GlowPart {
public:
  // Once a frame. `effects` can be null. `vexx`: the middle of his body. `time`: of the game, in seconds. Nothing if the setting is off,
  // or nothing that shines is near.
  std::optional<CharacterGlow> Update(const SolidWorld& world, const ParticleEffects* effects, const Vector& vexx, float time);

private:
  LavaGlow m_lava;
  GlowOn m_vexx;
  float m_time = -1000;
  std::vector<const GlowLook*> m_looks; // of the effects in the library; null: no light
  // Only to use their memory again
  std::vector<ParticleWorld::Shown> m_shown;
  std::vector<Glow> m_glows;
};

} // namespace vexxed
