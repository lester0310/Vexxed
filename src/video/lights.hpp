// Lets the graphics chip light what is drawn.
#pragma once

#include "files/matrix.hpp"
#include "game/level_lights.hpp"

#include <dolphin/mtx.h>

namespace vexxed {

// One more light for a character, which is not of the level
struct CharacterGlow {
  Vector position; // in the level
  std::array<std::uint8_t, 3> color;
  std::array<std::uint8_t, 3> tint; // all of him takes on this colour: most of its light is red, and he is often as red as he can be
};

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
