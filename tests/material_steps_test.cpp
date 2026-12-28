// Tests of the order in which the layers of a material are put together.
#include "video/material_steps.hpp"

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>

using namespace vexxed;
using Color = MaterialStep::Color;
using Alpha = MaterialStep::Alpha;
using Blending = MaterialSet::Blending;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

// A material with layers of these kinds. Their opacities are 0.9, 0.8, 0.7 and so on.
static MaterialSteps Plan(std::initializer_list<std::uint32_t> kinds, Blending blending = Blending::Solid, float opacity = 1) {
  MaterialSet::Material material;
  material.blending = blending;
  float value = 0.9f;
  for (const std::uint32_t kind : kinds) {
    MaterialSet::Layer layer;
    layer.kind = kind;
    layer.opacity = value;
    value -= 0.1f;
    material.layers.push_back(layer);
  }
  return PlanMaterial(material, opacity);
}

struct Expected {
  Color color;
  int layer;
};
static bool Has(const MaterialSteps& plan, std::initializer_list<Expected> expected) {
  if (plan.count != expected.size())
    return false;
  const MaterialStep* step = plan.begin();
  for (const Expected& one : expected) {
    if (step->color != one.color || step->layer != one.layer)
      return false;
    ++step;
  }
  return true;
}
static bool Near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

int main() {
  // The usual ones: a picture, with or without baked light
  CHECK(Has(Plan({1}), {{Color::LitPicture, 0}}) && !Plan({1}).hasBakedLight);
  CHECK(Has(Plan({1, 3}), {{Color::StoreLamps, -1}, {Color::StoreLight, 1}, {Color::LitPicture, 0}}) && Plan({1, 3}).hasBakedLight);
  CHECK(Has(Plan({1, 1, 3}), {{Color::StoreLamps, -1}, {Color::StoreLight, 2}, {Color::Picture, 0}, {Color::MixByVertex, 1}, {Color::ApplyLight, -1}}));
  CHECK(Has(Plan({1, 1, 1}), {{Color::Picture, 0}, {Color::MixByVertex, 2}, {Color::ApplyLight, -1}})); // the last replaces the second
  CHECK(Has(Plan({}), {{Color::OnlyLight, -1}}));
  CHECK(Has(Plan({3}), {{Color::StoreLamps, -1}, {Color::StoreLight, 0}, {Color::OnlyLight, -1}}));
  CHECK(Has(Plan({0}), {{Color::LitPicture, 0}}));
  CHECK(Has(Plan({1, 0}), {{Color::LitPicture, 0}}));

  // Reflections are added on top, whatever their kind
  for (const std::uint32_t kind : {6u, 7u, 19u}) {
    const auto plan = Plan({1, kind});
    CHECK(Has(plan, {{Color::LitPicture, 0}, {Color::Add, 1}}));
    CHECK(!plan.steps[0].isReflection && plan.steps[1].isReflection && Near(plan.steps[1].opacity, 0.8f));
  }
  CHECK(Has(Plan({1, 6, 19}), {{Color::LitPicture, 0}, {Color::Add, 1}, {Color::Add, 2}}));
  // With two pictures, the light comes last and falls on the reflection too
  CHECK(Has(Plan({1, 1, 19, 3}), {{Color::StoreLamps, -1}, {Color::StoreLight, 3}, {Color::Picture, 0}, {Color::MixByVertex, 1}, {Color::Add, 2}, {Color::ApplyLight, -1}}));
  CHECK(Has(Plan({19}), {{Color::OnlyLight, -1}, {Color::Add, 0}}));

  // A shiny picture says where the next layer can be seen
  const auto shiny = Plan({15, 19, 10, 3});
  CHECK(Has(shiny, {{Color::StoreLamps, -1}, {Color::StoreLight, 3}, {Color::LitPicture, 0}, {Color::AddWhereShiny, 1}, {Color::Multiply, 2}}));
  CHECK(shiny.steps[2].storesShine && Near(shiny.steps[2].opacity, 0.8f) && !shiny.steps[3].storesShine); // that of the reflection
  CHECK(Has(Plan({15, 6, 19}), {{Color::LitPicture, 0}, {Color::AddWhereShiny, 1}, {Color::Add, 2}}));
  CHECK(Has(Plan({15, 20}), {{Color::LitPicture, 0}, {Color::AddWhereShiny, 1}}));
  CHECK(Has(Plan({15, 1}), {{Color::LitPicture, 0}, {Color::MixByShine, 1}, {Color::ApplyLight, -1}}));
  CHECK(Has(Plan({15}), {{Color::LitPicture, 0}}) && !Plan({15}).steps[0].storesShine);

  // So does a mask, but with its colours and without being seen itself
  const auto masked = Plan({1, 4, 19}, Blending::Transparent);
  CHECK(Has(masked, {{Color::LitPicture, 0}, {Color::StoreMask, 1}, {Color::AddWhereMasked, 2}}));
  CHECK(Near(masked.steps[1].opacity, 0.7f) && masked.steps[1].alpha == Alpha::Keep && masked.steps[2].alpha == Alpha::Keep);
  CHECK(Has(Plan({1, 4}), {{Color::LitPicture, 0}}));

  // Details darken what is there
  CHECK(Has(Plan({1, 10, 19}), {{Color::LitPicture, 0}, {Color::Add, 2}, {Color::Multiply, 1}}));
  CHECK(Has(Plan({1, 10, 10}), {{Color::LitPicture, 0}, {Color::Multiply, 1}, {Color::Multiply, 2}}));
  CHECK(Has(Plan({10}), {{Color::LitPicture, 0}}));

  // What shines by itself needs no light, unless it lies on something else
  CHECK(Has(Plan({20, 19, 3}), {{Color::HalfPicture, 0}, {Color::Add, 1}}) && !Plan({20, 3}).hasBakedLight);
  CHECK(Has(Plan({20, 20}), {{Color::HalfPicture, 0}, {Color::Add, 1}}));
  CHECK(Has(Plan({1, 20, 3}), {{Color::StoreLamps, -1}, {Color::StoreLight, 2}, {Color::LitPicture, 0}, {Color::Add, 1}}));

  // How see-through it is
  const auto lastAlpha = [](const MaterialSteps& plan) { return plan.steps[plan.count - 1].alpha; };
  CHECK(lastAlpha(Plan({1})) == Alpha::Model && lastAlpha(Plan({1, 19}, Blending::Solid, 0.5f)) == Alpha::Model);
  CHECK(lastAlpha(Plan({1}, Blending::Holes)) == Alpha::Picture);
  CHECK(lastAlpha(Plan({1}, Blending::Transparent)) == Alpha::Picture); // its own opacity is less than 1
  CHECK(lastAlpha(Plan({20}, Blending::Transparent)) == Alpha::PictureAndVertex);
  CHECK(lastAlpha(Plan({1, 10}, Blending::Transparent)) == Alpha::PictureAndBefore);
  CHECK(Has(Plan({1}, Blending::Holes, 0.5f), {{Color::LitPicture, 0}, {Color::Keep, -1}}));
  CHECK(lastAlpha(Plan({1}, Blending::Holes, 0.5f)) == Alpha::ModelAndBefore);
  // Two-picture transparent water (e.g. ac1_14 with material opacity 0.4) must end with ModelAndBefore alpha.
  CHECK(lastAlpha(Plan({1, 1, 3}, Blending::Transparent, 0.4f)) == Alpha::ModelAndBefore);
  MaterialSet::Material clear;
  clear.blending = Blending::Transparent;
  clear.layers.resize(1);
  CHECK(PlanMaterial(clear).steps[0].alpha == Alpha::PictureAndVertex); // an opacity of 1 leaves it to the vertices

  // More layers than the chip has places for
  CHECK(Plan({3, 1, 1, 4, 19, 4, 19, 6, 6, 6, 7, 7, 10, 10}, Blending::Holes, 0.5f).count <= MaterialSteps::kMost);

  // The place in the picture of a reflection. This camera looks towards smaller z, so its right is that of the level.
  const auto matrix = ReflectionMatrix({{{1, 0, 0, 50}, {0, 1, 0, 60}, {0, 0, 1, 70}}});
  const auto at = [&](std::size_t row, float x, float y, float z) {
    return matrix[row][0] * x + matrix[row][1] * y + matrix[row][2] * z + matrix[row][3];
  };
  CHECK(Near(at(0, 0, 0, 1), 0.5f) && Near(at(1, 0, 0, 1), 0.5f)); // looks at the camera, wherever that is
  CHECK(Near(at(0, 1, 0, 0), 0) && Near(at(1, 0, 1, 0), 0));       // to the right; up
  CHECK(Near(at(0, -1, 0, 0), 1) && Near(at(1, 0, -1, 0), 1));

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
