// What Vexx's body does on top of his animations: his legs stand on uneven ground, his back leans into curves, his feet
// lie flat while he slides, his legs bend out of the wall that he climbs, and he looks at things that are worth it. See docs/notes/posture.md.
#pragma once

#include "animation/pose.hpp"
#include "collision/solid_world.hpp"
#include "files/vector.hpp"
#include "player/vexx.hpp"
#include "player/vexx_settings.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace vexxed {

// Something that he looks at when it is not further away than `range`
struct Interest {
  Vector place{};
  float range = 0;
  std::optional<std::size_t> solid{}; // its number in SolidWorld::Objects(): it does not hide itself
};

// The place of the most interesting thing that he can see from `eye`, where he looks along `yaw`; nothing if there is none
std::optional<Vector> FindInterest(const std::vector<Interest>& things, const Vector& eye, float yaw, const SolidWorld& solids);

class VexxPosture {
public:
  // `clip`: the animation that he shows. `interest`: what FindInterest has found. `seconds` since the last time
  void Update(const VexxSettings& settings, const Vexx& vexx, Clip clip, const std::optional<Vector>& interest, float seconds);

  // His left arm points to this place in the level.
  void PointAt(const std::optional<Vector>& place) { m_pointsAt = place; }

  // Like the function PoseBones, but with all this. `place`: that of his model in the level
  std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& pose, const Matrix& place,
                                const SolidWorld& solids) const;

  bool LooksAtSomething() const { return m_looks > 0; }

private:
  struct Angles {
    float down = 0, left = 0; // radians
  };
  Vector m_ground{0, 1, 0};  // away from it; follows the real one after a moment
  bool m_slides = false;
  float m_slideLean = 0;     // radians, more than 0 is to the left
  float m_curveLean = 0;
  std::optional<Vector> m_pointsAt;
  struct Probe {
    Vector from, way;
  };
  std::optional<Probe> m_legs; // while he holds on to something: finds the wall in front of his legs
  Vector m_velocity{};       // the last time
  Clip m_clip = Clip::Count;
  float m_clipTime = 0;
  bool m_mayLook = true, m_eyesRest = false;
  float m_looks = 0;         // how much, from 0 to 1
  Angles m_neck{}, m_head{}; // where they are turned to. Not yet limited to what they can do
};

} // namespace vexxed
