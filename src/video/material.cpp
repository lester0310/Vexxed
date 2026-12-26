#include "material.hpp"

#include "picture.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cstddef>

namespace vexxed {
namespace {

using Layer = MaterialSet::Layer;

bool IsPicture(std::uint32_t kind) { return kind == Layer::kPicture || kind == Layer::kPicture2; }

// The layers that are drawn so far. Reflections and the other effects are still missing.
struct Selection {
  const Layer* light = nullptr;
  const Layer* pictures[2] = {};
  int count = 0;
};

Selection Select(const std::vector<Layer>& layers) {
  Selection selection;
  for (std::size_t i = 0; i < layers.size(); ++i) {
    const std::uint32_t kind = layers[i].kind;
    if (kind == Layer::kLight)
      selection.light = &layers[i];
    // After a mask or a shiny picture, the next layer belongs to it.
    const bool isPaired = i > 0 && (layers[i - 1].kind == Layer::kMask || layers[i - 1].kind == Layer::kShinyPicture);
    if (IsPicture(kind) && !isPaired) {
      selection.count = std::min(selection.count + 1, 2);
      selection.pictures[selection.count - 1] = &layers[i];
    }
  }
  if (selection.count == 0) {
    const auto it = std::find_if(layers.begin(), layers.end(), [](const Layer& layer) {
      return layer.kind != Layer::kLight && layer.kind != Layer::kReflection && layer.kind != Layer::kReflection2 &&
             layer.kind != Layer::kReflection3;
    });
    if (it != layers.end()) {
      selection.pictures[0] = &*it;
      selection.count = 1;
    }
  }
  return selection;
}

// Gives the layer the texture place with the same number as the drawing step.
void SetUpLayer(const Layer& layer, const std::vector<Film>& textures, float seconds, int step) {
  static const Texture kWhite = WhiteTexture();
  const bool known = layer.texture >= 0 && static_cast<std::size_t>(layer.texture) < textures.size();
  UseTexture(known ? textures[static_cast<std::size_t>(layer.texture)].At(seconds) : kWhite, step, true);
  const auto coordinates = static_cast<GXTexCoordID>(step);
  const u32 matrixNumber = GX_TEXMTX0 + static_cast<u32>(step) * 3;
  const bool scaled = layer.kind != Layer::kLight;
  const auto move = layer.Move(seconds);
  Mtx matrix = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
  if (scaled) {
    matrix[0][0] = layer.scaleU;
    matrix[0][3] = layer.scaleU * move[0];
    matrix[1][1] = layer.scaleV;
    matrix[1][3] = layer.scaleV * move[1];
  }
  GXLoadTexMtxImm(matrix, matrixNumber, GX_MTX2x4);
  GXSetTexCoordGen(coordinates, GX_TG_MTX2x4, layer.coordinates == 1 ? GX_TG_TEX1 : GX_TG_TEX0, matrixNumber);
  GXSetTevOrder(static_cast<GXTevStageID>(step), coordinates, static_cast<GXTexMapID>(step), GX_COLOR0A0);
}

struct Step {
  GXTevColorArg color[4];
  GXTevAlphaArg alpha[4];
  GXTevScale scale = GX_CS_SCALE_1;
  GXTevRegID output = GX_TEVPREV;
};

void SetUpStep(int number, const Step& step, float opacity) {
  const auto stage = static_cast<GXTevStageID>(number);
  GXSetTevColorIn(stage, step.color[0], step.color[1], step.color[2], step.color[3]);
  GXSetTevAlphaIn(stage, step.alpha[0], step.alpha[1], step.alpha[2], step.alpha[3]);
  GXSetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, step.scale, GX_TRUE, step.output);
  GXSetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  const auto value = static_cast<u8>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
  GXSetTevKColor(static_cast<GXTevKColorID>(number), GXColor{255, 255, 255, value});
  GXSetTevKAlphaSel(stage, static_cast<GXTevKAlphaSel>(GX_TEV_KASEL_K0_A + number));
  GXSetTevKColorSel(stage, static_cast<GXTevKColorSel>(GX_TEV_KCSEL_K0_A + number));
}

} // namespace

Texture WhiteTexture() {
  Texture texture;
  texture.width = texture.height = 4;
  texture.pixels.assign(TextureLevelSize(texture.format, 4, 4), 0xFF);
  return texture;
}

// The steps and their formulas are those of render_stage.cpp in Vexx Decompiled.
void SetUpMaterial(const MaterialSet::Material& material, const std::vector<Film>& textures, float seconds, float opacity) {
  GXSetCullMode(material.twoSided ? GX_CULL_NONE : GX_CULL_FRONT);
  if (material.blending == MaterialSet::Blending::Holes) {
    GXSetZCompLoc(GX_FALSE);
    GXSetAlphaCompare(GX_GEQUAL, static_cast<u8>(128 * std::clamp(opacity, 0.0f, 1.0f)), GX_AOP_AND, GX_LEQUAL, 255);
  } else {
    GXSetZCompLoc(GX_TRUE);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
  }

  const Selection selection = Select(material.layers);
  const bool transparent = material.blending == MaterialSet::Blending::Transparent;
  // In a solid material, the opacity stored in the pictures means nothing.
  const bool solid = material.blending == MaterialSet::Blending::Solid;
  const GXTevColorArg light = selection.light ? GX_CC_C1 : GX_CC_RASC;
  const GXTevScale scale = selection.light ? GX_CS_SCALE_2 : GX_CS_SCALE_1;
  int steps = 0;
  if (selection.light) {
    // Baked light, times the colour of the vertices
    SetUpLayer(*selection.light, textures, seconds, steps);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO},
                        {GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO}, GX_CS_SCALE_1, GX_TEVREG1}, 1);
  }
  int layers = steps;
  if (selection.count == 0) {
    GXSetTevOrder(static_cast<GXTevStageID>(steps), GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, light}, {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA}, scale}, 1);
  } else if (!selection.light && selection.pictures[0]->kind == Layer::kGlow) {
    // These shine by themselves, whatever the light: the first at half its brightness, and the others are added to it.
    for (const Layer& layer : material.layers) {
      if (layer.kind != Layer::kGlow)
        continue;
      SetUpLayer(layer, textures, seconds, steps);
      const GXTevAlphaArg seen = solid ? GX_CA_KONST : GX_CA_TEXA;
      if (steps == 0)
        SetUpStep(steps, {{GX_CC_ZERO, GX_CC_HALF, GX_CC_TEXC, GX_CC_ZERO}, {GX_CA_ZERO, seen, solid ? GX_CA_KONST : GX_CA_RASA, GX_CA_ZERO}}, 1);
      else
        SetUpStep(steps, {{GX_CC_ZERO, GX_CC_KONST, GX_CC_TEXC, GX_CC_CPREV}, {GX_CA_ZERO, GX_CA_KONST, seen, GX_CA_APREV}}, layer.opacity);
      ++steps;
    }
    layers = steps;
  } else if (selection.count == 1) {
    // The opacity of these pictures says where the reflection shows, not where the model is see-through
    const std::uint32_t kind = selection.pictures[0]->kind;
    const bool isMask = kind == Layer::kShinyPicture || kind == Layer::kMask || kind == Layer::kMask2;
    SetUpLayer(*selection.pictures[0], textures, seconds, steps);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_TEXC, light, GX_CC_ZERO},
                        {GX_CA_ZERO, isMask || solid ? GX_CA_KONST : GX_CA_TEXA, transparent ? GX_CA_RASA : GX_CA_KONST, GX_CA_ZERO},
                        scale},
              isMask ? 1 : selection.pictures[0]->opacity);
    layers = steps;
  } else {
    // Two pictures: the opacity of the vertices says how much of each
    SetUpLayer(*selection.pictures[0], textures, seconds, steps);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_TEXC, GX_CC_ONE, GX_CC_ZERO}, {GX_CA_ZERO, solid ? GX_CA_KONST : GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO}},
              selection.pictures[0]->opacity);
    SetUpLayer(*selection.pictures[1], textures, seconds, steps);
    SetUpStep(steps++, {{GX_CC_TEXC, GX_CC_CPREV, GX_CC_RASA, GX_CC_ZERO}, {GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO}}, 1);
    layers = steps;
    GXSetTevOrder(static_cast<GXTevStageID>(steps), GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_CPREV, light, GX_CC_ZERO}, {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV}, scale}, 1);
  }
  constexpr int kMostSteps = 4; // each has its own constant for the opacity
  if (opacity < 1 && steps < kMostSteps) {
    GXSetTevOrder(static_cast<GXTevStageID>(steps), GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR_NULL);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV}, {GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO}}, opacity);
  }
  GXSetNumTevStages(static_cast<u8>(steps));
  GXSetNumTexGens(static_cast<u8>(layers));
}

void FinishMaterials() {
  GXSetZCompLoc(GX_TRUE);
  GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
}

} // namespace vexxed
