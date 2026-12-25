// Prepares the graphics chip for the materials of the game's models.
#pragma once

#include "files/materials.hpp"
#include "files/texture.hpp"

#include <vector>

namespace vexxed {

// Stands in for a texture that cannot be shown.
Texture WhiteTexture();

// `textures` are those that the model names, in the same order. They must stay in memory until the frame
// has been drawn.
void SetUpMaterial(const MaterialSet::Material& material, const std::vector<Texture>& textures);

// Call this after the last model, so that the materials do not change what is drawn next.
void FinishMaterials();

} // namespace vexxed
