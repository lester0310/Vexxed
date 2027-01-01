// Lets the graphics chip light what is drawn.
#pragma once

#include "files/matrix.hpp"
#include "game/glow_lights.hpp"
#include "game/level_lights.hpp"

#include <dolphin/mtx.h>

namespace vexxed {

// The lights of all that comes later, until the next call. `camera`: from the level to the camera
void SetLights(LevelLights lights, const Mtx camera);
// For something that is shown alone: one lamp to the upper left of the camera
void SetLamp();

// Those that reach something at this place in the level
LevelLights::Chosen ChooseLights(LitKind kind, const Matrix& place);
// Call it after the last program for the chip that has nothing to do with models, and for each other choice.
void UseLights(LitKind kind, const LevelLights::Chosen& chosen, const CharacterGlow* glow = nullptr);

// Of a picture with stored light, where it is black
float LeastLight();

// For GX_PNMTX0 and those after it. The turn has no size, so that large models are not brighter than small ones.
void LoadPlace(const Matrix& toCamera, unsigned int number);

} // namespace vexxed
