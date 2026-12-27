// Planks that hang between two fixed ends, and give way where Vexx stands: the objects "Spring Manager". Each plank joins one
// with the event "RegSrng", and says its place in the row. Without graphics.
// The rules follow CSpringManager and CSpringSystem in SpringManager.cpp and SpringSystem.cpp of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace vexxed {

struct RopeSettings {
  float tension = 0;       // of the springs between the planks
  float drag = 0;          // how much a moving plank is slowed down
  float push = 0;          // of whoever stands on a plank
  float pace = 0;          // of its time
  float mass = 0, damping = 0; // of planks that do not say their own
  float gravity = 0;
  float farthest = 0;      // from Vexx: beyond, it rests; 0: never

  void Apply(const TextPart& settings); // actor_variables, first of the type and then of the object
};

class RopeBridge {
public:
  struct Plank {
    std::size_t object;
    int order;     // in the row
    float mass;    // 0: it is fixed. -1: as in the settings
    float damping; // of the spring to the next one. -1: as in the settings
    Vector position{}, velocity{};
    float untilNext = 0; // metres between the two when nothing pulls
  };

  explicit RopeBridge(const RopeSettings& settings) : m_settings(&settings) {}

  void Join(const Plank& plank); // before the first Update
  // `grounds`: the objects on which somebody stands
  void Update(float seconds, std::span<const std::size_t> grounds);
  const std::vector<Plank>& Planks() const { return m_planks; }
  Vector Degrees(std::size_t plank) const; // it lies along the way from the plank before to the next one
  const RopeSettings& Settings() const { return *m_settings; }

private:
  void Begin();
  void Step(float seconds, std::span<const std::size_t> grounds);

  const RopeSettings* m_settings;
  std::vector<Plank> m_planks;
  std::vector<Vector> m_forces;
  bool m_hasBegun = false;
};

} // namespace vexxed
