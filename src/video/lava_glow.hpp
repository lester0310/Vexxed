// The graphics setting "Glowing lights", which is not in the original: where lava or fire is close to Vexx, a warm light falls on
// him from there. The level gives off no light by itself.
#pragma once

#include "collision/solid_world.hpp"
#include "game/glow_lights.hpp"

#include <optional>

namespace vexxed {

void SetLavaGlow(bool isOn); // and the light of the other things that shine
bool HasLavaGlow();

class LavaGlow {
public:
  // Once a frame. `vexx`: the middle of his body. `time`: of the game, in seconds. Nothing if it is off, or no lava is near.
  std::optional<Glow> Update(const SolidWorld& world, const Vector& vexx, float time);

private:
  Vector m_from{}, m_wantedFrom{}; // where the light is, seen from him
  float m_strength = 0, m_wantedStrength = 0;
  float m_time = -1000, m_lookedAt = -1000;
};

} // namespace vexxed
