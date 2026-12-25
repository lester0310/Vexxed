// Draws fixed models.
#pragma once

#include "files/matrix.hpp"
#include "files/model.hpp"
#include "files/texture.hpp"

#include <dolphin/mtx.h>

#include <vector>

namespace vexxed {

// Draws the model in the middle of the screen, as large as fits, turned around its vertical axis.
// `textures` are those that the model names, in the same order. Everything must stay in memory until
// the frame has been drawn.
void DrawModel(const Model& model, const std::vector<Texture>& textures, float degrees);

// A model that stands in one or more places.
struct PlacedModel {
  Model model;
  std::vector<Texture> textures;
  std::vector<Matrix> places;
};

// Draws all of them, seen from a camera that has been set up. The same rules count.
void DrawModels(const std::vector<PlacedModel>& models, const Mtx view);

} // namespace vexxed
