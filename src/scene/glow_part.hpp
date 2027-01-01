// Collects what shines in the level, and lights Vexx, the creatures and the level with it: lava, and the particle effects and objects that
// game/glow_lights.hpp knows.
#pragma once

#include "game/glow_lights.hpp"
#include "video/lava_glow.hpp"
#include "video/particle_effects.hpp"

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace vexxed {

struct Scene;

class GlowPart {
public:
  // Once a frame, before the models are drawn. `time`: of the game, in seconds
  void Update(Scene& scene, float time);

private:
  void Collect(const Scene& scene, float time);
  void Light(Scene& scene, float passed);

  LavaGlow m_lava;
  GlowAges m_ages;
  std::vector<GlowOn> m_characters; // for each of Scene::levelCharacters
  bool m_isOn = false;
  float m_time = -1000;
  std::vector<const GlowLook*> m_looks; // of the effects in the library; null: no light
  std::optional<std::vector<std::pair<std::size_t, const GlowLook*>>> m_objects; // those of the level that can shine, once they have been looked for
  // Only to use their memory again
  std::vector<ParticleWorld::Shown> m_shown;
  std::vector<Glow> m_glows;
};

} // namespace vexxed
