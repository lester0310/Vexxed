// Lets the graphics chip mix the fog of the level into what is drawn.
#pragma once

#include "game/level_fog.hpp"

namespace vexxed {

enum class FogUse {
  None,  // the stars, the sky, the sun, and everything that is not in the level
  Usual,
  Black, // for what is added to the picture or taken from it: it fades away
};

// The fog of all that comes later, until the next call. It starts with None.
void SetFog(const LevelFog& fog);
// Call it after the camera has been set up, and again if the projection changes.
void UseFog(FogUse use);

} // namespace vexxed
