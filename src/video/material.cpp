#include "material.hpp"

#include "lights.hpp"
#include "material_steps.hpp"
#include "picture.hpp"
#include "shadow.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace vexxed {
namespace {

using Layer = MaterialSet::Layer;
using Color = MaterialStep::Color;
using Alpha = MaterialStep::Alpha;

// Only for reflections. All of a picture share it, so it is loaded once.
constexpr u32 kReflectionMatrix = GX_TEXMTX9;
bool g_reflectionsTurn = false;

// Gives the layer the texture place with this number.
void SetUpLayer(const Layer& layer, const std::vector<Film>& textures, float seconds, int place, bool isReflection, float sharper) {
  static const Texture kWhite = WhiteTexture();
  const bool known = layer.texture >= 0 && static_cast<std::size_t>(layer.texture) < textures.size();
  UseTexture(known ? textures[static_cast<std::size_t>(layer.texture)].At(seconds) : kWhite, place, true, sharper);
  const auto coordinates = static_cast<GXTexCoordID>(place);
  if (isReflection) {
    GXSetTexCoordGen(coordinates, GX_TG_MTX2x4, GX_TG_NRM, kReflectionMatrix);
    return;
  }
  const u32 matrixNumber = GX_TEXMTX0 + static_cast<u32>(place) * 3;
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
}

// The chip has four colours that do not change within a model. Each of their 16 parts can be a number of its own.
class Constants {
public:
  // Returns the number of the part, or -1 for 1, which needs none.
  int Add(float value) {
    if (value >= 1)
      return -1;
    m_parts[static_cast<std::size_t>(m_count)] = static_cast<u8>(std::max(value, 0.0f) * 255.0f);
    return m_count++;
  }
  void Load() const {
    for (int i = 0; i * 4 < m_count; ++i) {
      const u8* parts = &m_parts[static_cast<std::size_t>(i) * 4];
      GXSetTevKColor(static_cast<GXTevKColorID>(i), GXColor{parts[0], parts[1], parts[2], parts[3]});
    }
  }
  static GXTevKColorSel ForColor(int part) {
    return part < 0 ? GX_TEV_KCSEL_1 : static_cast<GXTevKColorSel>(GX_TEV_KCSEL_K0_R + part % 4 * 4 + part / 4);
  }
  static GXTevKAlphaSel ForAlpha(int part) {
    return part < 0 ? GX_TEV_KASEL_1 : static_cast<GXTevKAlphaSel>(GX_TEV_KASEL_K0_R + part % 4 * 4 + part / 4);
  }

private:
  std::array<u8, 16> m_parts{};
  int m_count = 0;
};
static_assert(MaterialSteps::kMost + 2 <= 16); // two for the shadow
static_assert(MaterialSteps::kMost < 16); // the opacity of each step, and that of the model once

// The result is d + a * (1 - c) + b * c.
struct ColorFormula {
  GXTevColorArg a, b, c, d;
};
struct AlphaFormula {
  GXTevAlphaArg a, b, c, d;
};

ColorFormula FormulaOf(Color color, GXTevColorArg light) {
  switch (color) {
  case Color::StoreLamps: return {GX_CC_ZERO, GX_CC_ONE, GX_CC_HALF, GX_CC_RASC}; // taken away, not added
  case Color::StoreLight: return {GX_CC_TEXC, GX_CC_ONE, GX_CC_KONST, GX_CC_C1};
  case Color::OnlyLight: return {GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, light};
  case Color::LitPicture: return {GX_CC_ZERO, GX_CC_TEXC, light, GX_CC_ZERO};
  case Color::Picture: return {GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC};
  case Color::HalfPicture: return {GX_CC_ZERO, GX_CC_HALF, GX_CC_TEXC, GX_CC_ZERO};
  case Color::MixByVertex: return {GX_CC_TEXC, GX_CC_CPREV, GX_CC_RASA, GX_CC_ZERO};
  case Color::MixByShine: return {GX_CC_TEXC, GX_CC_CPREV, GX_CC_A0, GX_CC_ZERO};
  case Color::Add: return {GX_CC_ZERO, GX_CC_KONST, GX_CC_TEXC, GX_CC_CPREV};
  case Color::AddWhereShiny: return {GX_CC_ZERO, GX_CC_A0, GX_CC_TEXC, GX_CC_CPREV};
  case Color::StoreMask: return {GX_CC_ZERO, GX_CC_KONST, GX_CC_TEXC, GX_CC_ZERO};
  case Color::AddWhereMasked: return {GX_CC_ZERO, GX_CC_C0, GX_CC_TEXC, GX_CC_CPREV};
  case Color::Multiply: return {GX_CC_ZERO, GX_CC_TEXC, GX_CC_CPREV, GX_CC_ZERO};
  case Color::ApplyLight: return {GX_CC_ZERO, GX_CC_CPREV, light, GX_CC_ZERO};
  case Color::Keep: break;
  }
  return {GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV};
}

AlphaFormula FormulaOf(Alpha alpha) {
  switch (alpha) {
  case Alpha::One: // the constant is 1, or the opacity of the model
  case Alpha::Model: return {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_KONST};
  case Alpha::Vertex: return {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA};
  case Alpha::Picture: return {GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO};
  case Alpha::PictureAndVertex: return {GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO};
  case Alpha::PictureAndBefore: return {GX_CA_ZERO, GX_CA_TEXA, GX_CA_APREV, GX_CA_ZERO};
  case Alpha::AddPicture: return {GX_CA_ZERO, GX_CA_KONST, GX_CA_TEXA, GX_CA_APREV};
  case Alpha::ModelAndBefore: return {GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO};
  case Alpha::Keep: break;
  }
  return {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV};
}

bool NeedsLight(Color color) { return color == Color::OnlyLight || color == Color::LitPicture || color == Color::ApplyLight; }

// Steps 22 and 23: first how dark the shadow is, from its picture and its light, and then what is left of the colour.
void AddShadow(int& steps, int& places) {
  const auto dark = static_cast<GXTevStageID>(steps++), stage = static_cast<GXTevStageID>(steps++);
  UseShadowPicture(places);
  GXSetTevOrder(dark, static_cast<GXTexCoordID>(places), static_cast<GXTexMapID>(places), GX_COLOR1A1);
  ++places;
  GXSetTevColorIn(dark, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
  GXSetTevAlphaIn(dark, GX_CA_ZERO, GX_CA_RASA, GX_CA_TEXA, GX_CA_ZERO);
  GXSetTevColorOp(dark, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetTevAlphaOp(dark, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVREG2);
  GXSetTevOrder(stage, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  GXSetTevColorIn(stage, GX_CC_CPREV, GX_CC_ZERO, GX_CC_A2, GX_CC_ZERO);
  GXSetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
  GXSetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
}

} // namespace

struct MaterialPlanCache {
  MaterialSet::Blending blending = MaterialSet::Blending::Solid;
  std::vector<float> layerOpacities;
  bool hasOpaque = false, hasFaded = false;
  MaterialSteps opaque, faded;

  bool Matches(const MaterialSet::Material& material) const {
    if (blending != material.blending || layerOpacities.size() != material.layers.size())
      return false;
    for (std::size_t i = 0; i < layerOpacities.size(); ++i)
      if (layerOpacities[i] != material.layers[i].opacity)
        return false;
    return true;
  }
  void Reset(const MaterialSet::Material& material) {
    blending = material.blending;
    layerOpacities.resize(material.layers.size());
    for (std::size_t i = 0; i < layerOpacities.size(); ++i)
      layerOpacities[i] = material.layers[i].opacity;
    hasOpaque = hasFaded = false;
  }
};

static const MaterialSteps& CachedPlan(const MaterialSet::Material& material, float opacity) {
  if (!material.planCache)
    material.planCache = std::make_shared<MaterialPlanCache>();
  auto& cache = *material.planCache;
  if (!cache.Matches(material))
    cache.Reset(material);
  if (opacity < 1) {
    if (!cache.hasFaded) {
      cache.faded = PlanMaterial(material, opacity);
      cache.hasFaded = true;
    }
    return cache.faded;
  }
  if (!cache.hasOpaque) {
    cache.opaque = PlanMaterial(material, 1.0f);
    cache.hasOpaque = true;
  }
  return cache.opaque;
}

Texture WhiteTexture() {
  Texture texture;
  texture.width = texture.height = 4;
  texture.pixels.assign(TextureLevelSize(texture.format, 4, 4), 0xFF);
  return texture;
}

// The formulas are those of render_stage.cpp in Vexx Decompiled.
void SetUpMaterial(const MaterialSet::Material& material, const std::vector<Film>& textures, float seconds, float opacity,
                   bool isShadowed) {
  if (material.blending == MaterialSet::Blending::Transparent)
    opacity *= material.opacity;
  GXSetCullMode(material.twoSided ? GX_CULL_NONE : GX_CULL_FRONT);
  if (material.blending == MaterialSet::Blending::Holes) {
    GXSetZCompLoc(GX_FALSE);
    constexpr float kOpaque = 160; // CPS2MaterialManager::SetMaterialAlpha
    GXSetAlphaCompare(GX_GEQUAL, static_cast<u8>(kOpaque * std::clamp(opacity, 0.0f, 1.0f)), GX_AOP_AND, GX_LEQUAL, 255);
  } else {
    GXSetZCompLoc(GX_TRUE);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
  }

  const float sharper = material.blending == MaterialSet::Blending::Holes ? 2.5f : 0; // else, leaves far away would become thin
  const MaterialSteps& plan = CachedPlan(material, opacity);
  const GXTevColorArg light = plan.hasBakedLight ? GX_CC_C1 : GX_CC_RASC;
  Constants constants;
  int number = 0, places = 0;
  for (const MaterialStep& step : plan) {
    const auto stage = static_cast<GXTevStageID>(number++);
    if (step.layer >= 0) {
      SetUpLayer(material.layers[static_cast<std::size_t>(step.layer)], textures, seconds, places, step.isReflection, sharper);
      GXSetTevOrder(stage, static_cast<GXTexCoordID>(places), static_cast<GXTexMapID>(places), GX_COLOR0A0);
      ++places;
    } else {
      GXSetTevOrder(stage, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    }
    const bool isMask = step.color == Color::StoreMask;
    const ColorFormula color = FormulaOf(step.color, light);
    GXSetTevColorIn(stage, color.a, color.b, color.c, color.d);
    const bool isLamps = step.color == Color::StoreLamps, isLight = step.color == Color::StoreLight;
    const bool isDouble = isLamps || (plan.hasBakedLight && NeedsLight(step.color));
    GXSetTevColorOp(stage, isLamps ? GX_TEV_SUB : GX_TEV_ADD, GX_TB_ZERO, isDouble ? GX_CS_SCALE_2 : GX_CS_SCALE_1,
                    isLamps ? GX_FALSE : GX_TRUE, isLamps || isLight ? GX_TEVREG1 : isMask ? GX_TEVREG0 : GX_TEVPREV);
    const Alpha wanted = step.storesShine ? Alpha::Picture : step.alpha;
    const AlphaFormula alpha = FormulaOf(wanted);
    GXSetTevAlphaIn(stage, alpha.a, alpha.b, alpha.c, alpha.d);
    GXSetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, step.storesShine ? GX_TEVREG0 : GX_TEVPREV);

    const bool usesModel = wanted == Alpha::Model || wanted == Alpha::ModelAndBefore;
    const int ownPart = isLight ? constants.Add(LeastLight()) : step.color == Color::Add || isMask || wanted == Alpha::Picture ? constants.Add(step.opacity) : -1;
    GXSetTevKColorSel(stage, Constants::ForColor(ownPart));
    GXSetTevKAlphaSel(stage, Constants::ForAlpha(usesModel ? constants.Add(opacity) : wanted == Alpha::One ? -1 : ownPart));
  }
  constants.Load();
  constexpr int kMostPlaces = 8; // of textures in the chip
  isShadowed = isShadowed && places < kMostPlaces;
  if (isShadowed)
    AddShadow(number, places);
  GXSetNumChans(isShadowed ? 2 : 1);
  GXSetNumTevStages(static_cast<u8>(number));
  GXSetNumTexGens(static_cast<u8>(places));
}

void SetUpReflections(const Matrix& camera) {
  const auto matrix = ReflectionMatrix(camera);
  Mtx loaded = {};
  for (std::size_t row = 0; row < matrix.size(); ++row)
    std::copy_n(matrix[row].data(), 4, loaded[row]);
  GXLoadTexMtxImm(loaded, kReflectionMatrix, GX_MTX2x4);
}

void SetReflectionsTurn(bool doTurn) { g_reflectionsTurn = doTurn; }
bool ReflectionsTurn() { return g_reflectionsTurn; }

void SetUpReflectionsFor(const Matrix& view) {
  if (!g_reflectionsTurn)
    return;
  Matrix turned = view;
  for (auto& row : turned) // the size of the object must not count
    if (const float length = std::hypot(row[0], row[1], row[2]); length > 0)
      for (std::size_t i = 0; i < 3; ++i)
        row[i] /= length;
  SetUpReflections(turned);
}

void FinishMaterials() {
  GXSetZCompLoc(GX_TRUE);
  GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
}

} // namespace vexxed
