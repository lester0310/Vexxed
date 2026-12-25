#include "model.hpp"

#include "camera.hpp"
#include "character.hpp"
#include "material.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>

namespace vexxed {
namespace {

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

// The places as matrices from the model to the camera
using Views = std::vector<Matrix>;

void LoadView(const Matrix& view) {
  Mtx matrix;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row].data(), 4, matrix[row]);
  GXLoadPosMtxImm(matrix, GX_PNMTX0);
}

void DrawStrips(const Model& model, const std::vector<Film>& textures, const Views& views, bool transparent, float seconds) {
  std::optional<std::size_t> material, vertices;
  for (const Model::Strips& strips : model.strips) {
    if ((model.materials[strips.material].blending == Model::Blending::Transparent) != transparent)
      continue;
    if (material != strips.material)
      SetUpMaterial(model.materials[strips.material], textures, seconds);
    if (vertices != strips.vertices)
      SetUpVertices(model.vertices[strips.vertices]);
    material = strips.material;
    vertices = strips.vertices;
    for (const Matrix& view : views) {
      LoadView(view);
      GXCallDisplayList(strips.commands.data(), static_cast<u32>(strips.commands.size()));
    }
  }
}

void DrawSortedTriangles(const Model& model, const std::vector<Film>& textures, const Matrix& view, float seconds) {
  if (model.triangles.empty())
    return;
  LoadView(view);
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
    SetUpMaterial(model.materials[material], textures, seconds);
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

// Fixed models have their light in the colours of their vertices.
void SetUpFixedLight() {
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
}

// `views`: those of the models, then those of the characters
void DrawAll(const std::vector<std::pair<const Model*, const std::vector<Film>*>>& models,
             const std::vector<PlacedCharacter>& characters, const std::vector<Views>& views, float seconds) {
  SetUpFixedLight();
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
  for (std::size_t i = 0; i < models.size(); ++i)
    DrawStrips(*models[i].first, *models[i].second, views[i], false, seconds);
  for (std::size_t i = 0; i < characters.size(); ++i) {
    for (const Matrix& view : views[models.size() + i])
      DrawCharacterParts(characters[i].character, characters[i].vertices, characters[i].textures, view, false, seconds);
  }

  // What can be seen through comes last, from back to front.
  struct Item {
    float depth;
    std::size_t model;
    const Matrix* view;
  };
  std::vector<Item> items;
  for (std::size_t i = 0; i < models.size(); ++i) {
    const Model& model = *models[i].first;
    const bool hasTransparent = !model.triangles.empty() || std::any_of(model.strips.begin(), model.strips.end(), [&](const auto& strips) {
      return model.materials[strips.material].blending == Model::Blending::Transparent;
    });
    if (!hasTransparent)
      continue;
    const std::array<float, 3> middle = {(model.low[0] + model.high[0]) / 2, (model.low[1] + model.high[1]) / 2,
                                         (model.low[2] + model.high[2]) / 2};
    for (const Matrix& view : views[i])
      items.push_back({Transform(view, middle)[2], i, &view});
  }
  for (std::size_t i = 0; i < characters.size(); ++i) {
    const Character& character = characters[i].character;
    if (std::none_of(character.materials.begin(), character.materials.end(),
                     [](const auto& material) { return material.blending == Character::Blending::Transparent; }))
      continue;
    for (const Matrix& view : views[models.size() + i])
      items.push_back({view[2][3], models.size() + i, &view});
  }
  std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth < b.depth; });
  for (const Item& item : items) {
    if (item.model >= models.size()) {
      const PlacedCharacter& placed = characters[item.model - models.size()];
      DrawCharacterParts(placed.character, placed.vertices, placed.textures, *item.view, true, seconds);
      continue;
    }
    const auto& [model, textures] = models[item.model];
    SetUpFixedLight();
    GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
    DrawStrips(*model, *textures, {*item.view}, true, seconds);
    DrawSortedTriangles(*model, *textures, *item.view, seconds);
  }
  FinishMaterials();
}

Matrix ToMatrix(const Mtx view) {
  Matrix out;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row], 4, out[row].data());
  return out;
}

} // namespace

void DrawModel(const Model& model, const std::vector<Film>& textures, float degrees, float seconds) {
  Mtx view;
  SetUpCamera(model.low, model.high, degrees, view);
  DrawAll({{&model, &textures}}, {}, {{ToMatrix(view)}}, seconds);
}

void DrawModels(const std::vector<PlacedModel>& models, const std::vector<PlacedCharacter>& characters, const Mtx view,
                float seconds) {
  const Matrix camera = ToMatrix(view);
  std::vector<std::pair<const Model*, const std::vector<Film>*>> list;
  std::vector<Views> views;
  const auto addViews = [&](const std::vector<Matrix>& places) {
    Views& out = views.emplace_back();
    for (const Matrix& place : places)
      out.push_back(Multiply(camera, place));
  };
  for (const PlacedModel& placed : models) {
    list.emplace_back(&placed.model, &placed.textures);
    addViews(placed.places);
  }
  for (const PlacedCharacter& placed : characters)
    addViews(placed.places);
  DrawAll(list, characters, views, seconds);
}

} // namespace vexxed
