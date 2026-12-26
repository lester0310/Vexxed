// Finds the water of a level: invisible objects, called regions, with a density. The water that can be seen is only a
// picture. Regions can be put together, so that one is a part of another one, or a hole in it.
//
// region.cpp and FindRegions in scene_level_management_suite.cpp of Vexx Decompiled.
#pragma once

#include "collision/water.hpp"
#include "game/level_effects.hpp"

#include <vector>

namespace vexxed {

std::vector<Water> FindWater(const LinkedLevel& level, const Level::ReadFile& read);

} // namespace vexxed
