// The shot of Vexx's ground blast. In the original it is a particle that nobody sees (jinx\ground_blast\collision_sphere_explosion):
// it flies down, and when it meets the ground or a creature, its links strike everything around that place. It draws nothing.
// See docs/notes/attacks.md.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"

#include <optional>
#include <span>

namespace vexxed {

class GroundBlast {
public:
  // All as in the file of the particle
  static constexpr float kSpeed = 30, kLifetime = 0.25f;
  static constexpr float kRadius = 2.5f, kDamage = 1, kBack = 6, kUp = 3;

  struct Target {
    Vector middle{};
    float radius = 0;
  };

  void Start(const Vector& place) { m_place = place, m_left = kLifetime; }
  // Where it has hit something in this time, if so. Then it is gone.
  std::optional<Vector> Update(float seconds, const SolidWorld& world, std::span<const Target> targets);

private:
  Vector m_place{};
  float m_left = 0; // seconds
};

} // namespace vexxed
