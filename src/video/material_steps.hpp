// Decides in which steps the graphics chip puts the layers of a material together.
//
// Each step changes the colour that the steps before it have made. The rules follow render_stage.cpp of Vexx
// Decompiled. This part needs no graphics, so that it can be tested alone: material.cpp gives the steps to the chip.
#pragma once

#include "files/materials.hpp"
#include "files/matrix.hpp"

#include <array>
#include <cstddef>

namespace vexxed {

struct MaterialStep {
  // "Light" is the baked light, or that of the lamps and the vertices alone if the material has none.
  // "Shine" is the opacity stored in a shiny picture, times that of the layer after it.
  enum class Color {
    StoreLamps, // keeps twice their light, less 1
    StoreLight, // adds the picture of the baked light to it, for the steps after it
    OnlyLight,  // no picture at all
    LitPicture,
    Picture,     // without light, because a second one comes
    HalfPicture, // shines by itself, whatever the light
    MixByVertex, // the opacity of the vertices says how much of this picture and of the one before
    MixByShine,
    Add,          // times its opacity
    AddWhereShiny,
    StoreMask,    // keeps the picture, to be used by the next step
    AddWhereMasked,
    Multiply,
    ApplyLight, // to all that there is so far
    Keep,
  };
  // How much hides what is behind. It means nothing in a solid material, which only has the opacity of the model.
  enum class Alpha { Keep, One, Vertex, Picture, PictureAndVertex, PictureAndBefore, AddPicture, Model, ModelAndBefore };

  Color color = Color::Keep;
  Alpha alpha = Alpha::Keep;
  int layer = -1;           // number in Material::layers, or -1
  float opacity = 1;        // of the layer
  bool isReflection = false; // the direction of the surface chooses the place in the picture
  bool storesShine = false;
};

struct MaterialSteps {
  static constexpr std::size_t kMostLayers = 7; // the chip has places for 8 textures, one for the baked light
  static constexpr std::size_t kMost = kMostLayers + 5;
  std::array<MaterialStep, kMost> steps;
  std::size_t count = 0;
  bool hasBakedLight = false;

  const MaterialStep* begin() const { return steps.data(); }
  const MaterialStep* end() const { return steps.data() + count; }
};

// `opacity`: of the whole model
MaterialSteps PlanMaterial(const MaterialSet::Material& material, float opacity = 1);

// Takes the direction of a surface (x, y, z, 1) to the place in the picture of a reflection. The picture shows what is
// around the camera: its middle is seen on what looks straight at the camera or away from it. `camera`: from the level
// to the camera. Like the original, this does not know how the model is turned.
std::array<std::array<float, 4>, 2> ReflectionMatrix(const Matrix& camera);

} // namespace vexxed
