// Prepares the graphics chip for the materials of the game's models.
#pragma once

#include "files/film.hpp"
#include "files/materials.hpp"
#include "files/matrix.hpp"
#include "files/texture.hpp"

#include <vector>

namespace vexxed {

// Stands in for a texture that cannot be shown.
Texture WhiteTexture();

// `textures` are those that the model names, in the same order. They must stay in memory until the frame
// has been drawn. `seconds` chooses the picture of those that move. `opacity`: of the whole model
// `isShadowed`: Vexx's shadow falls on it, see shadow.hpp.
void SetUpMaterial(const MaterialSet::Material& material, const std::vector<Film>& textures, float seconds, float opacity = 1,
                   bool isShadowed = false);

// Call this before the first model of a picture. `camera`: from the level to the camera
void SetUpReflections(const Matrix& camera);

// The original shows the same place of a reflection however an object is turned. This lets it turn with the object.
void SetReflectionsTurn(bool doTurn);
bool ReflectionsTurn();
// Before an object is drawn that is seen like this, with its own place and size. Does nothing unless reflections turn.
void SetUpReflectionsFor(const Matrix& view);

// Call this after the last model, so that the materials do not change what is drawn next.
void FinishMaterials();

} // namespace vexxed
