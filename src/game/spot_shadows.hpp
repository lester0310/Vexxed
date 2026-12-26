// The dark spots below the characters and objects of a level that have one, see shadows.hpp.
#pragma once

#include "collision/solid_world.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"
#include "game/level_links.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace vexxed {

class SpotShadows {
public:
  static constexpr const char* kModel = "data\\actors\\devices\\creatureshadow\\creatureshadow.mtf";

  explicit SpotShadows(const LinkedLevel& level);
  bool IsEmpty() const { return m_spots.empty(); }

  struct Spot {
    Matrix place; // of the model
    float opacity;
  };
  struct Vexx { // the player moves him, so the level does not know where he is
    std::size_t object;
    Vector position;
  };
  // Those that can be seen now. `camera`: its position
  std::vector<Spot> Find(const LevelLinks& links, const SolidWorld& solids, const Vector& camera, const std::optional<Vexx>& vexx) const;

private:
  struct Owner {
    std::size_t object;
    SpotShadow shadow;
    bool isBoss; // its spot can be seen from everywhere
  };
  std::vector<Owner> m_spots;
};

} // namespace vexxed
