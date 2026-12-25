// Draws a fixed model.
#pragma once

#include "files/model.hpp"
#include "files/texture.hpp"

#include <vector>

namespace vexxed {

// Stands in for a texture that cannot be shown.
Texture WhiteTexture();

// Draws the model in the middle of the screen, as large as fits, turned around its vertical axis.
// `textures` are those that the model names, in the same order. Everything must stay in memory until
// the frame has been drawn.
void DrawModel(const Model& model, const std::vector<Texture>& textures, float degrees);

} // namespace vexxed
