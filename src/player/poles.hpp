// Finds the poles of a level that Vexx can climb. They are objects of their own kind, most of them invisible, and do not
// stop him. All 124 of the game stand upright.
//
// InitializePoleActorList in player_actor_query.cpp of Vexx Decompiled.
#pragma once

#include "collision/solid_world.hpp"
#include "game/level_effects.hpp"

#include <vector>

namespace vexxed {

std::vector<Pole> FindPoles(const LinkedLevel& level, const Level::ReadFile& read);

} // namespace vexxed
