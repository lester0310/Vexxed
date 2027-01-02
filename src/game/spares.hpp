// How many of each thing a level keeps ready for the event "SpawnActor".
#pragma once

#include <string>

namespace vexxed {

// 0: the level does not make it. What creatures hold and spit is in src/video/creature_things.hpp, lights are in glow_lights.hpp.
// `makers`: how many objects of the level can make one
int CountSpares(const std::string& file, int makers);

} // namespace vexxed
