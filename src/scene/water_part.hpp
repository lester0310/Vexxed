#pragma once

#include "collision/solid_world.hpp"
#include "files/level.hpp"
#include "game/water_surface.hpp"
#include "video/model.hpp"

#include <cstddef>
#include <vector>

namespace vexxed {

class WaterPart {
public:
  // The water is only where there is ground below it.
  void Add(std::size_t modelIndex, std::vector<PlacedModel>& level, const SolidWorld& solids,
           const Level::Object::Water& settings);
  void Update(std::vector<PlacedModel>& level, float seconds) const;

private:
  struct Water {
    std::size_t model; // in `level`
    WaterSurface surface;
  };
  std::vector<Water> m_waters;
};

} // namespace vexxed
