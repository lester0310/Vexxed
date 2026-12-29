#include "material_steps.hpp"

#include <algorithm>
#include <cstdint>

namespace vexxed {
namespace {

using Layer = MaterialSet::Layer;
using Color = MaterialStep::Color;
using Alpha = MaterialStep::Alpha;

bool IsPicture(std::uint32_t kind) { return kind == Layer::kPicture || kind == Layer::kPicture2; }
bool IsMask(std::uint32_t kind) { return kind == Layer::kMask || kind == Layer::kMask2; }
bool IsGlow(std::uint32_t kind) { return kind == Layer::kGlow || kind == Layer::kGlow2; }
bool IsMultiplied(std::uint32_t kind) { return kind == Layer::kDetail || kind == Layer::kDetail2; }
bool IsReflection(std::uint32_t kind) {
  return kind == Layer::kReflection || kind == Layer::kReflection2 || kind == Layer::kReflection3;
}

// The numbers of the layers in the order in which they are used
struct Order {
  std::array<int, MaterialSteps::kMostLayers> layers{};
  std::size_t count = 0;
  int pictures = 0;

  void Add(std::size_t layer) {
    const auto number = static_cast<int>(layer);
    if (count < layers.size() && std::find(layers.begin(), layers.begin() + count, number) == layers.begin() + count)
      layers[count++] = number;
  }
};

Order FindOrder(const std::vector<Layer>& layers) {
  Order order;
  const auto each = [&](auto&& isWanted) {
    for (std::size_t i = 0; i < layers.size(); ++i) {
      if (isWanted(layers[i].kind))
        order.Add(i);
    }
  };
  for (std::size_t i = 0; i < layers.size(); ++i) {
    // After a mask or a shiny picture, the next layer belongs to it.
    const bool isPaired = i > 0 && (layers[i - 1].kind == Layer::kMask || layers[i - 1].kind == Layer::kShinyPicture);
    if (!IsPicture(layers[i].kind) || isPaired)
      continue;
    if (order.pictures == 2) { // the last one replaces the second
      order.layers[order.count - 1] = static_cast<int>(i);
    } else {
      order.Add(i);
      ++order.pictures;
    }
  }
  for (std::size_t i = 0; i < layers.size(); ++i) {
    if (!IsMask(layers[i].kind) && layers[i].kind != Layer::kShinyPicture)
      continue;
    order.Add(i);
    if (i + 1 < layers.size() && layers[i + 1].kind != Layer::kLight)
      order.Add(i + 1);
  }
  each(IsGlow);
  each(IsReflection);
  each(IsMultiplied);
  return order;
}

// Whether the shine of a picture is used by a layer of this kind
bool UsesShine(std::uint32_t kind) {
  return IsPicture(kind) || IsGlow(kind) || IsReflection(kind) || IsMultiplied(kind);
}

} // namespace

MaterialSteps PlanMaterial(const MaterialSet::Material& material, float opacity) {
  const auto& layers = material.layers;
  const bool isSolid = material.blending == MaterialSet::Blending::Solid;
  // The transparency of their picture says where they are cut out, so it must stay: it is no shine, and no glow adds to it.
  const bool hasHoles = material.blending == MaterialSet::Blending::Holes;
  const bool isTransparent = material.blending == MaterialSet::Blending::Transparent;
  MaterialSteps plan;
  const auto add = [&](const MaterialStep& step) { plan.steps[plan.count++] = step; };

  // What shines by itself needs no light.
  const auto light = std::find_if(layers.begin(), layers.end(), [](const Layer& layer) { return layer.kind == Layer::kLight; });
  if (light != layers.end() && !IsGlow(layers[0].kind)) {
    plan.hasBakedLight = true;
    add({Color::StoreLamps, Alpha::One});
    add({Color::StoreLight, Alpha::One, static_cast<int>(light - layers.begin())});
  }

  const Order order = FindOrder(layers);
  const std::size_t first = plan.count;
  int pictures = 0;
  bool isShiny = false, isMasked = false; // what the step before has stored
  for (std::size_t i = 0; i < order.count; ++i) {
    const int number = order.layers[i];
    const Layer& layer = layers[static_cast<std::size_t>(number)];
    const Layer* next = i + 1 < order.count ? &layers[static_cast<std::size_t>(order.layers[i + 1])] : nullptr;
    const bool wasShiny = isShiny;
    isShiny = false;
    MaterialStep step;
    step.layer = number;
    step.opacity = layer.opacity;
    const bool isFirst = plan.count == first;
    if (IsMask(layer.kind)) {
      if (!next)
        continue; // nothing uses it
      step.color = Color::StoreMask;
      step.opacity = next->opacity;
      isMasked = true;
      if (isFirst) // nothing to add to yet
        add({Color::OnlyLight, Alpha::Vertex});
    } else if (IsReflection(layer.kind)) {
      if (isFirst)
        add({Color::OnlyLight, Alpha::Vertex});
      step.color = isMasked ? Color::AddWhereMasked : wasShiny ? Color::AddWhereShiny : Color::Add;
      step.alpha = wasShiny ? Alpha::Vertex : Alpha::Keep;
      step.isReflection = true;
      isMasked = false;
    } else if (IsGlow(layer.kind)) {
      step.color = isFirst ? Color::HalfPicture : wasShiny ? Color::AddWhereShiny : Color::Add;
      step.alpha = isFirst ? Alpha::PictureAndVertex : hasHoles ? Alpha::Keep : wasShiny ? Alpha::One : Alpha::AddPicture;
    } else if (IsMultiplied(layer.kind) && !isFirst) {
      step.color = Color::Multiply;
      step.alpha = wasShiny ? Alpha::PictureAndVertex : Alpha::PictureAndBefore;
    } else {
      isShiny = !hasHoles && layer.kind == Layer::kShinyPicture && next && UsesShine(next->kind);
      step.storesShine = isShiny;
      if (isShiny)
        step.opacity = next->opacity;
      if (pictures == 0) {
        step.color = order.pictures > 1 ? Color::Picture : Color::LitPicture;
        step.alpha = isTransparent && order.pictures <= 1 && step.opacity >= 1 ? Alpha::PictureAndVertex : Alpha::Picture;
      } else if (pictures == 1) {
        step.color = wasShiny ? Color::MixByShine : Color::MixByVertex;
        step.alpha = Alpha::One;
      } else {
        continue; // no material of the game has a third one
      }
      ++pictures;
    }
    add(step);
  }
  if (plan.count == first) {
    // No layer that the port knows
    const auto other = std::find_if(layers.begin(), layers.end(), [](const Layer& layer) { return layer.kind != Layer::kLight; });
    if (other == layers.end())
      add({Color::OnlyLight, Alpha::Vertex});
    else
      add({Color::LitPicture, Alpha::PictureAndVertex, static_cast<int>(other - layers.begin())});
  }
  if (pictures > 1)
    add({Color::ApplyLight, Alpha::Keep});
  if (isSolid)
    plan.steps[plan.count - 1].alpha = Alpha::Model;
  else if (opacity < 1)
    add({Color::Keep, Alpha::ModelAndBefore});
  return plan;
}

std::array<std::array<float, 4>, 2> ReflectionMatrix(const Matrix& camera) {
  std::array<std::array<float, 4>, 2> matrix;
  for (std::size_t row = 0; row < 2; ++row)
    matrix[row] = {-camera[row][0] / 2, -camera[row][1] / 2, -camera[row][2] / 2, 0.5f};
  return matrix;
}

} // namespace vexxed
