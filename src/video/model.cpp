#include "model.hpp"

#include "picture.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>

namespace vexxed {
namespace {

using Layer = Model::Layer;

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
void SetUpLayer(const Layer& layer, const std::vector<Texture>& textures, int step) {
  static const Texture kWhite = WhiteTexture();
  const bool known = layer.texture >= 0 && static_cast<std::size_t>(layer.texture) < textures.size();
  UseTexture(known ? textures[static_cast<std::size_t>(layer.texture)] : kWhite, step, true);
  const auto coordinates = static_cast<GXTexCoordID>(step);
  const u32 matrixNumber = GX_TEXMTX0 + static_cast<u32>(step) * 3;
  const bool scaled = layer.kind != Layer::kLight;
  Mtx matrix = {{scaled ? layer.scaleU : 1, 0, 0, 0}, {0, scaled ? layer.scaleV : 1, 0, 0}, {0, 0, 1, 0}};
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
}

// The steps and their formulas are those of render_stage.cpp in Vexx Decompiled.
void SetUpMaterial(const Model::Material& material, const std::vector<Texture>& textures) {
  GXSetCullMode(material.twoSided ? GX_CULL_NONE : GX_CULL_FRONT);
  if (material.blending == Model::Blending::Holes) {
    GXSetZCompLoc(GX_FALSE);
    GXSetAlphaCompare(GX_GEQUAL, 128, GX_AOP_AND, GX_LEQUAL, 255);
  } else {
    GXSetZCompLoc(GX_TRUE);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
  }

  const Selection selection = Select(material.layers);
  const bool transparent = material.blending == Model::Blending::Transparent;
  const GXTevColorArg light = selection.light ? GX_CC_C1 : GX_CC_RASC;
  const GXTevScale scale = selection.light ? GX_CS_SCALE_2 : GX_CS_SCALE_1;
  int steps = 0;
  if (selection.light) {
    // Baked light, times the colour of the vertices
    SetUpLayer(*selection.light, textures, steps);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO},
                        {GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO}, GX_CS_SCALE_1, GX_TEVREG1}, 1);
  }
  int layers = steps;
  if (selection.count == 0) {
    GXSetTevOrder(static_cast<GXTevStageID>(steps), GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, light}, {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA}, scale}, 1);
  } else if (selection.count == 1) {
    // The opacity of these pictures says where the reflection shows, not where the model is see-through
    const std::uint32_t kind = selection.pictures[0]->kind;
    const bool isMask = kind == Layer::kShinyPicture || kind == Layer::kMask || kind == Layer::kMask2;
    SetUpLayer(*selection.pictures[0], textures, steps);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_TEXC, light, GX_CC_ZERO},
                        {GX_CA_ZERO, isMask ? GX_CA_KONST : GX_CA_TEXA, transparent ? GX_CA_RASA : GX_CA_KONST, GX_CA_ZERO},
                        scale},
              isMask ? 1 : selection.pictures[0]->opacity);
    layers = steps;
  } else {
    // Two pictures: the opacity of the vertices says how much of each
    SetUpLayer(*selection.pictures[0], textures, steps);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_TEXC, GX_CC_ONE, GX_CC_ZERO}, {GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO}},
              selection.pictures[0]->opacity);
    SetUpLayer(*selection.pictures[1], textures, steps);
    SetUpStep(steps++, {{GX_CC_TEXC, GX_CC_CPREV, GX_CC_RASA, GX_CC_ZERO}, {GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO}}, 1);
    layers = steps;
    GXSetTevOrder(static_cast<GXTevStageID>(steps), GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    SetUpStep(steps++, {{GX_CC_ZERO, GX_CC_CPREV, light, GX_CC_ZERO}, {GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV}, scale}, 1);
  }
  GXSetNumTevStages(static_cast<u8>(steps));
  GXSetNumTexGens(static_cast<u8>(layers));
}

void SetUpVertices(const Model::Vertices& vertices) {
  constexpr auto kFormat = static_cast<GXVtxFmt>(Model::kVertexFormat);
  constexpr u8 kFraction = 9;
  GXClearVtxDesc();
  for (const GXAttr value : {GX_VA_POS, GX_VA_NRM, GX_VA_CLR0, GX_VA_TEX0, GX_VA_TEX1})
    GXSetVtxDesc(value, GX_INDEX16);
  const auto list = [](GXAttr value, const std::vector<std::uint8_t>& data, u8 stride) {
    GXSetArray(value, data.data(), static_cast<u32>(data.size()), stride, false); // false: big-endian
  };
  const bool isShort = vertices.shortPositions;
  GXSetVtxAttrFmt(kFormat, GX_VA_POS, GX_POS_XYZ, isShort ? GX_S16 : GX_F32, isShort ? kFraction : 0);
  list(GX_VA_POS, vertices.positions, isShort ? 6 : 12);
  GXSetVtxAttrFmt(kFormat, GX_VA_NRM, GX_NRM_XYZ, GX_S8, 0);
  list(GX_VA_NRM, vertices.normals, 3);
  GXSetVtxAttrFmt(kFormat, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  list(GX_VA_CLR0, vertices.colors, 4);
  for (std::size_t i = 0; i < 2; ++i) {
    const auto value = static_cast<GXAttr>(GX_VA_TEX0 + i);
    const bool isShortSet = vertices.shortCoordinates[i];
    GXSetVtxAttrFmt(kFormat, value, GX_TEX_ST, isShortSet ? GX_S16 : GX_F32, isShortSet ? kFraction : 0);
    list(value, vertices.coordinates[i], isShortSet ? 4 : 8);
  }
}

void DrawStrips(const Model& model, const std::vector<Texture>& textures, bool transparent) {
  std::optional<std::size_t> material, vertices;
  for (const Model::Strips& strips : model.strips) {
    if ((model.materials[strips.material].blending == Model::Blending::Transparent) != transparent)
      continue;
    if (material != strips.material)
      SetUpMaterial(model.materials[strips.material], textures);
    if (vertices != strips.vertices)
      SetUpVertices(model.vertices[strips.vertices]);
    material = strips.material;
    vertices = strips.vertices;
    GXCallDisplayList(strips.commands.data(), static_cast<u32>(strips.commands.size()));
  }
}

void DrawSortedTriangles(const Model& model, const std::vector<Texture>& textures, const Mtx view) {
  struct Item {
    float depth;
    const Model::Triangle* triangle;
  };
  std::vector<Item> items;
  items.reserve(model.triangles.size());
  for (const Model::Triangle& triangle : model.triangles) {
    const auto& c = triangle.center;
    items.push_back({view[2][0] * c[0] + view[2][1] * c[1] + view[2][2] * c[2] + view[2][3], &triangle});
  }
  // The camera looks towards smaller numbers, so the farthest triangle comes first.
  std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth < b.depth; });

  constexpr GXVtxFmt kFormat = GX_VTXFMT7;
  GXClearVtxDesc();
  for (const GXAttr value : {GX_VA_POS, GX_VA_NRM, GX_VA_CLR0, GX_VA_TEX0, GX_VA_TEX1})
    GXSetVtxDesc(value, GX_DIRECT);
  GXSetVtxAttrFmt(kFormat, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_TEX1, GX_TEX_ST, GX_F32, 0);
  constexpr std::ptrdiff_t kMostTriangles = 65535 / 3;
  for (auto first = items.begin(); first != items.end();) {
    const std::size_t material = first->triangle->material;
    auto last = first;
    while (last != items.end() && last - first < kMostTriangles && last->triangle->material == material)
      ++last;
    SetUpMaterial(model.materials[material], textures);
    GXSetCullMode(GX_CULL_NONE);
    GXBegin(GX_TRIANGLES, kFormat, static_cast<u16>((last - first) * 3));
    for (; first != last; ++first) {
      for (const auto& corner : first->triangle->corners) {
        GXPosition3f32(corner.position[0], corner.position[1], corner.position[2]);
        GXNormal3f32(corner.normal[0], corner.normal[1], corner.normal[2]);
        GXColor4u8(corner.color[0], corner.color[1], corner.color[2], corner.color[3]);
        GXTexCoord2f32(corner.coordinates[0][0], corner.coordinates[0][1]);
        GXTexCoord2f32(corner.coordinates[1][0], corner.coordinates[1][1]);
      }
    }
    GXEnd();
  }
}

} // namespace

Texture WhiteTexture() {
  Texture texture;
  texture.width = texture.height = 4;
  texture.pixels.assign(TextureLevelSize(texture.format, 4, 4), 0xFF);
  return texture;
}

void DrawModel(const Model& model, const std::vector<Texture>& textures, float degrees) {
  float middle[3];
  float radius = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    middle[i] = (model.low[i] + model.high[i]) / 2;
    radius += (model.high[i] - middle[i]) * (model.high[i] - middle[i]);
  }
  radius = std::max(std::sqrt(radius), 0.001f);

  constexpr float kFieldOfView = 40;
  constexpr float kPi = 3.14159265f;
  constexpr float kTilt = 20 * kPi / 180; // looks a little from above
  const float distance = radius / std::sin(kFieldOfView / 2 * kPi / 180);
  Mtx44 projection;
  C_MTXPerspective(projection, kFieldOfView, kScreenWidth / kScreenHeight, std::max(distance - radius, radius * 0.01f),
                   distance + radius);
  const float turn = degrees * kPi / 180;
  const float s = std::sin(turn), c = std::cos(turn);
  const float ts = std::sin(kTilt), tc = std::cos(kTilt);
  // Turn around the vertical axis, tilt, move away from the camera
  Mtx view = {{c, 0, s, 0}, {ts * s, tc, -ts * c, 0}, {-tc * s, ts, tc * c, -distance}};
  for (auto& row : view)
    row[3] -= row[0] * middle[0] + row[1] * middle[1] + row[2] * middle[2];

  SetUpFlatDrawing(); // for the screen area
  GXSetProjection(projection, GX_PERSPECTIVE);
  GXLoadPosMtxImm(view, GX_PNMTX0);
  GXLoadNrmMtxImm(view, GX_PNMTX0);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
  DrawStrips(model, textures, false);
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
  DrawStrips(model, textures, true);
  DrawSortedTriangles(model, textures, view);

  GXSetZCompLoc(GX_TRUE);
  GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
}

} // namespace vexxed
