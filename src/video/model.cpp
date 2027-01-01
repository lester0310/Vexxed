#include "model.hpp"

#include "camera.hpp"
#include "character.hpp"
#include "draw_budget.hpp"
#include "fog.hpp"
#include "lava_glow.hpp"
#include "lights.hpp"
#include "material.hpp"
#include "shadow.hpp"
#include "shine.hpp"
#include "view_area.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <tuple>
#include <utility>

namespace vexxed {
namespace {

// `hasPlaces`: each vertex says in which of the loaded places it is, see AddPlace.
// Returns false if there is no room for them in this frame.
bool SetUpVertices(const Model::Vertices& vertices, bool hasPlaces) {
  if (!TakeLists(vertices.positions.size() + vertices.normals.size() + vertices.colors.size() + vertices.coordinates[0].size() + vertices.coordinates[1].size()))
    return false;
  constexpr auto kFormat = static_cast<GXVtxFmt>(Model::kVertexFormat);
  constexpr u8 kFraction = 9;
  GXClearVtxDesc();
  if (hasPlaces)
    GXSetVtxDesc(GX_VA_PNMTXIDX, GX_DIRECT);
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
  return true;
}

// A place where a model stands
struct View {
  Matrix matrix; // from the model to the camera
  ViewArea area;
  float opacity = 1;
  Matrix place = kNoChange; // from the model to the level, for the lights and the shadow
  bool takesShadow = false; // those of a level do, not characters, backdrops or a model on its own
  float tanHalfFov = 0;             // for CStaticMeshResource::Render LOD choice
  std::size_t detail = Model::kBaseDetail;
  // The two below are only found out for what is drawn: there can be thousands of objects behind the camera.
  mutable std::optional<LevelLights::Chosen> chosen{};
  mutable std::optional<std::optional<ViewArea>> shadow{};

  const LevelLights::Chosen& Lights(LitKind kind) const {
    if (!chosen)
      chosen = ChooseLights(kind, place);
    return *chosen;
  }
  // If Vexx's shadow can fall on it: what his light sees
  const std::optional<ViewArea>& Shadow(const Model& model) const {
    if (!shadow) {
      std::optional<ViewArea> found;
      if (takesShadow)
        found = ShadowArea(place);
      if (found && !found->CanSee(model.low, model.high))
        found.reset();
      shadow.emplace(found);
    }
    return *shadow;
  }
};
using Views = std::vector<View>;

std::optional<DrawingLimit> g_limit;

View MakeView(const Matrix& matrix) {
  std::array<f32, 7> projection; // its kind, then the numbers of the camera that has been set up
  GXGetProjectionv(projection.data());
  View view{matrix, ViewArea(projection[1], projection[2], projection[3], projection[4], matrix)};
  view.tanHalfFov = projection[1] != 0 ? 1.0f / std::fabs(projection[1]) : 0.0f;
  if (g_limit)
    view.area.Limit(g_limit->inward, g_limit->distance, matrix);
  return view;
}

constexpr std::size_t kMostPlaces = 10; // that the graphics chip can hold at once

// Copies the commands, and lets every vertex say that it belongs to this place.
void AddPlace(const std::vector<std::uint8_t>& commands, std::size_t place, std::vector<std::uint8_t>& out) {
  constexpr std::size_t kHead = 3, kVertex = 10; // bytes: the kind and the number of vertices; five numbers
  const auto mark = static_cast<std::uint8_t>(GX_PNMTX0 + place * 3);
  out.resize(commands.size() + commands.size() / kVertex);
  const std::uint8_t* from = commands.data();
  const std::uint8_t* const end = from + commands.size();
  std::uint8_t* to = out.data();
  while (from != end) {
    if (*from == 0) { // does nothing
      ++from;
      continue;
    }
    const std::size_t count = static_cast<std::size_t>(from[1]) << 8 | from[2];
    std::memcpy(to, from, kHead);
    from += kHead;
    to += kHead;
    for (std::size_t i = 0; i < count; ++i, from += kVertex, to += kVertex + 1) {
      *to = mark;
      std::memcpy(to + 1, from, kVertex);
    }
  }
  out.resize(static_cast<std::size_t>(to - out.data()));
}

// `isCopied`: the model stands in several places. Then all of them are loaded first, so that Aurora can draw the
// copies with one call. There can be at most kMostPlaces.
void DrawStrips(const Model& model, const std::vector<Film>& textures, std::span<const View> views, bool transparent,
                bool isCopied, float seconds) {
  if (views.empty())
    return;
  if (isCopied) {
    for (std::size_t i = 0; i < views.size(); ++i)
      LoadPlace(views[i].matrix, static_cast<unsigned int>(i));
  }
  static std::vector<std::uint8_t> commands; // keeps its memory for the next time
  std::optional<std::size_t> material, vertices;
  bool isShadowed = false;
  const float opacity = views[0].opacity; // only what is drawn alone can have one
  const auto& stripList = model.StripsFor(views[0].detail);
  for (const Model::Strips& strips : stripList) {
    if ((opacity < 1 || model.materials[strips.material].blending == Model::Blending::Transparent) != transparent)
      continue;
    for (std::size_t i = 0; i < views.size(); ++i) {
      const View& view = views[i];
      if (!view.area.CanSee(strips.low, strips.high))
        continue;
      const auto& shadow = view.Shadow(model);
      const bool inShadow = shadow && shadow->CanSee(strips.low, strips.high);
      if (material != strips.material || isShadowed != inShadow)
        SetUpMaterial(model.materials[strips.material], textures, seconds, opacity, inShadow);
      isShadowed = inShadow;
      material = strips.material;
      if ((vertices != strips.vertices && !SetUpVertices(model.vertices[strips.vertices], isCopied)) ||
          !TakeCommands(strips.commands.size() + (isCopied ? strips.commands.size() / 10 : 0)))
        continue;
      vertices = strips.vertices;
      if (isCopied) {
        AddPlace(strips.commands, i, commands);
        GXCallDisplayList(commands.data(), static_cast<u32>(commands.size()));
      } else {
        LoadPlace(view.matrix, 0);
        GXCallDisplayList(strips.commands.data(), static_cast<u32>(strips.commands.size()));
      }
    }
  }
}

// What can be seen through, of all models together: CAlphaManager.
struct Clear {
  float depth;
  std::size_t item;                 // whose it is
  const Model::Triangle* triangle;  // null: everything of the item that is not sorted
};

void AddTriangles(const Model& model, const View& place, std::size_t item, std::vector<Clear>& out) {
  const auto& tris = model.TrianglesFor(place.detail);
  const auto& triLow = place.detail < model.details.size() ? model.details[place.detail].trianglesLow : model.trianglesLow;
  const auto& triHigh = place.detail < model.details.size() ? model.details[place.detail].trianglesHigh : model.trianglesHigh;
  if (tris.empty() || !place.area.CanSee(triLow, triHigh))
    return;
  const Matrix& view = place.matrix;
  for (const Model::Triangle& triangle : tris) {
    const auto& c = triangle.center;
    out.push_back({view[2][0] * c[0] + view[2][1] * c[1] + view[2][2] * c[2] + view[2][3], item, &triangle});
  }
}

void SetUpTriangles() {
  constexpr GXVtxFmt kFormat = GX_VTXFMT7;
  GXClearVtxDesc();
  for (const GXAttr value : {GX_VA_POS, GX_VA_NRM, GX_VA_CLR0, GX_VA_TEX0, GX_VA_TEX1})
    GXSetVtxDesc(value, GX_DIRECT);
  GXSetVtxAttrFmt(kFormat, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_TEX1, GX_TEX_ST, GX_F32, 0);
}

// Draws the first of these and those after it that have the same owner and material. Returns how many.
std::size_t DrawTriangles(const Model& model, const std::vector<Film>& textures, const View& place, std::span<const Clear> triangles, float seconds) {
  constexpr std::size_t kMost = 65535 / 3;
  const Clear& first = triangles.front();
  std::size_t count = 1;
  while (count < std::min(triangles.size(), kMost) && triangles[count].item == first.item && triangles[count].triangle &&
         triangles[count].triangle->material == first.triangle->material)
    ++count;
  if (!TakeCommands(count * 3 * 44)) // bytes of each corner, see below
    return count;
  const auto& shadow = place.Shadow(model);
  SetUpMaterial(model.materials[first.triangle->material], textures, seconds, place.opacity,
                shadow && shadow->CanSee(model.trianglesLow, model.trianglesHigh));
  GXSetCullMode(GX_CULL_NONE);
  GXBegin(GX_TRIANGLES, GX_VTXFMT7, static_cast<u16>(count * 3));
  for (const Clear& one : triangles.first(count)) {
    for (const auto& corner : one.triangle->corners) {
      GXPosition3f32(corner.position[0], corner.position[1], corner.position[2]);
      GXNormal3f32(corner.normal[0], corner.normal[1], corner.normal[2]);
      GXColor4u8(corner.color[0], corner.color[1], corner.color[2], corner.color[3]);
      GXTexCoord2f32(corner.coordinates[0][0], corner.coordinates[0][1]);
      GXTexCoord2f32(corner.coordinates[1][0], corner.coordinates[1][1]);
    }
  }
  GXEnd();
  return count;
}

// The camera looks towards smaller numbers, so the farthest comes first.
void Sort(std::vector<Clear>& all) {
  std::stable_sort(all.begin(), all.end(), [](const Clear& a, const Clear& b) { return a.depth < b.depth; });
}

void DrawSortedTriangles(const Model& model, const std::vector<Film>& textures, const View& place, float seconds) {
  std::vector<Clear> all;
  AddTriangles(model, place, 0, all);
  if (all.empty())
    return;
  Sort(all);
  SetUpTriangles();
  LoadPlace(place.matrix, 0);
  for (std::span<const Clear> rest = all; !rest.empty();)
    rest = rest.subspan(DrawTriangles(model, textures, place, rest, seconds));
}

// Whether its copies must be drawn one at a time, because each turns its reflections its own way
bool NeedsOwnReflections(const Model& model) {
  return ReflectionsTurn() && std::any_of(model.materials.begin(), model.materials.end(), [](const auto& material) {
    return std::any_of(material.layers.begin(), material.layers.end(), [](const auto& layer) {
      return layer.kind == Model::Layer::kReflection || layer.kind == Model::Layer::kReflection2 || layer.kind == Model::Layer::kReflection3;
    });
  });
}

struct Drawn {
  const Model* model;
  const std::vector<Film>* textures;
  LitKind lit;
};

// Adds the light of what shines to the solid parts of the models near it. They must have been drawn already.
void DrawShines(const std::vector<Drawn>& models, const std::vector<Views>& views, float seconds) {
  if (Shines().empty())
    return;
  UseFog(FogUse::Black);
  FinishMaterials();
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
  GXSetBlendMode(GX_BM_BLEND, GX_BL_INVDSTCLR, GX_BL_ONE, GX_LO_CLEAR); // less where it is bright already
  for (std::size_t i = 0; i < models.size(); ++i) {
    const auto& [model, textures, lit] = models[i];
    if (lit == LitKind::None)
      continue;
    for (const View& view : views[i]) {
      if (!view.takesShadow || view.opacity < 1)
        continue;
      for (const Shine& shine : Shines()) {
        const auto ball = FindShineBall(shine, view.place);
        if (!ball || !ball->Touches(model->low, model->high))
          continue;
        std::optional<std::size_t> material, vertices;
        for (const Model::Strips& strips : model->StripsFor(view.detail)) {
          const auto& used = model->materials[strips.material];
          if (used.blending != Model::Blending::Solid || !ball->Touches(strips.low, strips.high) || !view.area.CanSee(strips.low, strips.high))
            continue;
          if (vertices != strips.vertices && !SetUpVertices(model->vertices[strips.vertices], false))
            continue;
          vertices = strips.vertices;
          if (!TakeCommands(strips.commands.size()))
            continue;
          if (material != strips.material)
            UseShine(shine, used, *textures, view.place, seconds);
          material = strips.material;
          LoadPlace(view.matrix, 0);
          GXCallDisplayList(strips.commands.data(), static_cast<u32>(strips.commands.size()));
        }
      }
    }
  }
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
  UseFog(FogUse::Usual);
}

// Draws one piece of each kind in black, which changes nothing. Otherwise the game would stop for a moment when something shines for the
// first time, because the graphics card needs a program for each kind.
void PrepareShines(const std::vector<Drawn>& models, const std::vector<Views>& views, float seconds) {
  const Shine black{{}, 1, {}};
  std::set<std::tuple<bool, bool, bool, bool, bool, bool>> known;
  UseFog(FogUse::Black);
  FinishMaterials();
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
  GXSetBlendMode(GX_BM_BLEND, GX_BL_INVDSTCLR, GX_BL_ONE, GX_LO_CLEAR);
  for (std::size_t i = 0; i < models.size(); ++i) {
    const Model& model = *models[i].model;
    if (views[i].empty())
      continue;
    for (const Model::Strips& strips : model.StripsFor(Model::kBaseDetail)) {
      const auto& used = model.materials[strips.material];
      const auto& vertices = model.vertices[strips.vertices];
      if (used.blending != Model::Blending::Solid)
        continue;
      const auto main = used.MainPicture();
      if (!known.emplace(vertices.shortPositions, vertices.shortCoordinates[0], vertices.shortCoordinates[1], used.twoSided, main.has_value(),
                         main && used.layers[*main].coordinates == 1).second)
        continue;
      if (!SetUpVertices(vertices, false) || !TakeCommands(strips.commands.size()))
        return;
      UseShine(black, used, *models[i].textures, views[i][0].place, seconds);
      LoadPlace(views[i][0].matrix, 0);
      GXCallDisplayList(strips.commands.data(), static_cast<u32>(strips.commands.size()));
    }
  }
}

// `views`: those of the models, then those of the characters that can be seen
void DrawAll(const std::vector<Drawn>& models, const std::vector<PlacedCharacter>& characters, const std::vector<Views>& views, const Matrix& camera, float seconds) {
  SetUpReflections(camera);
  GXInvalidateVtxCache(); // the vertices can have changed since the last frame
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
  // Particles that shine could have been drawn before.
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  static Views visible; // these lists keep their memory for the next frame
  for (std::size_t i = 0; i < models.size(); ++i) {
    const auto& [model, textures, lit] = models[i];
    // Aurora prepares a material again for copies, so this must not depend on how many can be seen.
    const bool isCopied = views[i].size() > 1 && model->details.empty();
    visible.clear();
    for (View view : views[i]) {
      if (!model->details.empty() && view.tanHalfFov > 0) {
        const float dist = std::hypot(view.matrix[0][3], view.matrix[1][3], view.matrix[2][3]);
        view.detail = model->DetailFor(dist * view.tanHalfFov);
      }
      const auto& stripList = model->StripsFor(view.detail);
      if (view.opacity >= 1 && std::any_of(stripList.begin(), stripList.end(),
                                           [&](const auto& strips) { return view.area.CanSee(strips.low, strips.high); }))
        visible.push_back(view);
    }
    for (auto first = visible.begin(); first != visible.end();) {
      const LevelLights::Chosen lights = first->Lights(lit);
      const std::size_t detail = first->detail;
      auto last = first + 1;
      if (first->Shadow(*model)) { // the chip can only find the place in the shadow for one of them
        LoadShadowPlace(first->place);
      } else {
        last = std::stable_partition(first, visible.end(), [&](const View& view) { return view.detail == detail && view.Lights(lit) == lights && !view.Shadow(*model); });
        last = first + std::min<std::ptrdiff_t>(last - first, NeedsOwnReflections(*model) ? 1 : kMostPlaces);
      }
      UseLights(lit, lights);
      SetUpReflectionsFor(first->matrix);
      DrawStrips(*model, *textures, {first, last}, false, isCopied, seconds);
      first = last;
    }
  }
  DrawShines(models, views, seconds);
  for (std::size_t i = 0; i < characters.size(); ++i) {
    for (const View& view : views[models.size() + i]) {
      UseLights(LitKind::Character, view.Lights(LitKind::Character), characters[i].glow ? &*characters[i].glow : nullptr);
      SetUpReflectionsFor(view.matrix);
      DrawCharacterParts(characters[i].character, characters[i].vertices, characters[i].textures, {&view.matrix, 1}, false, seconds, view.opacity);
    }
  }

  // What can be seen through comes last, from back to front.
  struct Item {
    std::size_t model;
    const View* view;
  };
  static std::vector<Item> items;
  static std::vector<Clear> all;
  items.clear();
  all.clear();
  for (std::size_t i = 0; i < models.size(); ++i) {
    const Model& model = *models[i].model;
    const bool hasTransparent = std::any_of(model.strips.begin(), model.strips.end(), [&](const auto& strips) {
      return model.materials[strips.material].blending == Model::Blending::Transparent;
    });
    const std::array<float, 3> middle = {(model.low[0] + model.high[0]) / 2, (model.low[1] + model.high[1]) / 2,
                                         (model.low[2] + model.high[2]) / 2};
    for (const View& view : views[i]) {
      if (!hasTransparent && model.triangles.empty() && view.opacity >= 1)
        continue;
      if (hasTransparent || view.opacity < 1)
        all.push_back({Transform(view.matrix, middle)[2], items.size(), nullptr});
      AddTriangles(model, view, items.size(), all);
      items.push_back({i, &view});
    }
  }
  for (std::size_t i = 0; i < characters.size(); ++i) {
    const Character& character = characters[i].character;
    const bool hasTransparent = std::any_of(character.materials.begin(), character.materials.end(),
                                            [](const auto& material) { return material.blending == Character::Blending::Transparent; });
    for (const View& view : views[models.size() + i])
      if (hasTransparent || view.opacity < 1) {
        all.push_back({view.matrix[2][3], items.size(), nullptr});
        items.push_back({models.size() + i, &view});
      }
  }
  Sort(all);
  constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  std::size_t ready = kNone; // the item whose place and lights are loaded for triangles
  for (std::span<const Clear> rest = all; !rest.empty();) {
    const Clear& first = rest.front();
    const Item& item = items[first.item];
    if (item.model >= models.size()) {
      const PlacedCharacter& placed = characters[item.model - models.size()];
      UseLights(LitKind::Character, item.view->Lights(LitKind::Character), placed.glow ? &*placed.glow : nullptr);
      SetUpReflectionsFor(item.view->matrix);
      DrawCharacterParts(placed.character, placed.vertices, placed.textures, {&item.view->matrix, 1}, true, seconds, item.view->opacity);
      ready = kNone;
      rest = rest.subspan(1);
      continue;
    }
    const auto& [model, textures, lit] = models[item.model];
    if (ready != first.item) {
      UseLights(lit, item.view->Lights(lit));
      SetUpReflectionsFor(item.view->matrix);
      if (item.view->Shadow(*model))
        LoadShadowPlace(item.view->place);
      GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
    }
    if (!first.triangle) {
      DrawStrips(*model, *textures, {item.view, 1}, true, false, seconds);
      ready = kNone;
      rest = rest.subspan(1);
      continue;
    }
    if (ready == kNone)
      SetUpTriangles();
    if (ready != first.item)
      LoadPlace(item.view->matrix, 0);
    ready = first.item;
    rest = rest.subspan(DrawTriangles(*model, *textures, *item.view, rest, seconds));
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
  DrawModel(model, textures, ToMatrix(view), seconds);
}

void DrawModel(const Model& model, const std::vector<Film>& textures, const Matrix& camera, float seconds) {
  SetLamp();
  // The light in a picture is made for the level, with hardly any other light.
  const bool hasLight = std::any_of(model.materials.begin(), model.materials.end(), [](const auto& material) {
    return std::any_of(material.layers.begin(), material.layers.end(), [](const auto& layer) { return layer.kind == Model::Layer::kLight; });
  });
  const LitKind lit = hasLight ? LitKind::World : LitKind::Object;
  const View place = MakeView(camera);
  DrawAll({{&model, &textures, lit}}, {}, {{place}}, camera, seconds);
}

void LimitDrawing(const std::optional<DrawingLimit>& limit) { g_limit = limit; }

namespace {

// Where a model that turns is now. The places are not all at the same point of the turn.
const std::vector<Matrix>& Turned(const PlacedModel& model, float seconds) {
  constexpr float kTurn = 6.2831853f, kRise = 0.04f;
  static std::vector<Matrix> out;
  out = model.places;
  for (Matrix& place : out) {
    const float phase = place[0][3] + place[2][3], angle = std::fmod(seconds / model.turnSeconds, 1.0f) * kTurn + phase;
    const float c = std::cos(angle), s = std::sin(angle);
    place = Multiply(place, {{{c, 0, s, 0}, {0, 1, 0, kRise * std::sin(angle * 2)}, {-s, 0, c, 0}}});
  }
  return out;
}

} // namespace

void DrawModels(const std::vector<PlacedModel>& models, const std::vector<PlacedCharacter>& characters, const Mtx view,
                float seconds, bool everything) {
  const Matrix camera = ToMatrix(view);
  static std::vector<Drawn> list;
  static std::vector<Views> views;
  list.clear();
  views.resize(models.size() + characters.size());
  std::size_t next = 0;
  const auto addViews = [&](const std::vector<Matrix>& places, const std::vector<float>& opacities) -> Views& {
    Views& out = views[next++];
    out.clear();
    for (const Matrix& place : places) {
      // Two are enough to prepare a material, also for copies. All 2000 objects of a large level would be too much for Aurora if there is
      // a second level in the same picture.
      constexpr std::size_t kEnough = 2;
      out.push_back(everything && out.size() < kEnough ? View{Multiply(camera, place), ViewArea::Everything()} : MakeView(Multiply(camera, place)));
      out.back().place = place;
    }
    for (std::size_t i = 0; i < std::min(out.size(), opacities.size()); ++i)
      out[i].opacity = opacities[i];
    return out;
  };
  for (const PlacedModel& placed : models) {
    list.push_back({&placed.model, &placed.textures, placed.lit});
    const std::vector<Matrix>& places = placed.turnSeconds > 0 ? Turned(placed, seconds) : placed.places;
    for (View& one : addViews(places, placed.opacities)) // DrawStrips finds out which pieces can be seen
      one.takesShadow = true;
  }
  for (const PlacedCharacter& placed : characters) {
    // The box around the character as it is at this moment
    Box box = placed.box.value_or(Box{});
    if (!placed.box && !placed.vertices.empty()) {
      box = {placed.vertices[0].position, placed.vertices[0].position};
      for (const auto& vertex : placed.vertices)
        box.Add(vertex.position);
    }
    std::erase_if(addViews(placed.places, placed.opacities), [&](const View& view) { return !view.area.CanSee(box.low, box.high); });
  }
  if (everything && ShadowArea(kNoChange)) { // also prepare the materials for the shadow, in a corner of the screen
    std::array<u32, 4> scissor;
    GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
    GXSetScissor(0, 0, 1, 1);
    std::vector<Views> shadowed(views.begin(), views.begin() + static_cast<std::ptrdiff_t>(models.size()));
    for (View& one : std::views::join(shadowed))
      one.shadow.emplace(ViewArea::Everything());
    DrawAll(list, {}, shadowed, camera, seconds);
    GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
  }
  if (everything && HasLavaGlow())
    PrepareShines(list, views, seconds);
  DrawAll(list, characters, views, camera, seconds);
}

void DrawBackdrops(const std::vector<PlacedModel>& models, const Mtx view, float seconds) {
  if (models.empty())
    return;
  // The same camera, but it sees farther.
  constexpr float kNear = 1, kFar = 10000;
  std::array<f32, 7> before;
  GXGetProjectionv(before.data());
  auto projection = before;
  projection[5] = -kNear / (kFar - kNear);
  projection[6] = -kFar * kNear / (kFar - kNear);
  GXSetProjectionv(projection.data());

  GXInvalidateVtxCache();
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR); // the last frame ended with another one
  const Matrix camera = ToMatrix(view);
  SetUpReflections(camera);
  for (const PlacedModel& placed : models) {
    UseFog(placed.hasFog ? FogUse::Usual : FogUse::None);
    for (const Matrix& place : placed.places) {
      const View one{Multiply(camera, place), ViewArea::Everything()};
      UseLights(placed.lit, ChooseLights(placed.lit, place));
      SetUpReflectionsFor(one.matrix);
      DrawStrips(placed.model, placed.textures, {&one, 1}, false, false, seconds);
      DrawStrips(placed.model, placed.textures, {&one, 1}, true, false, seconds);
      DrawSortedTriangles(placed.model, placed.textures, one, seconds);
    }
  }
  FinishMaterials();
  UseFog(FogUse::None);
  GXSetProjectionv(before.data());
}

} // namespace vexxed
