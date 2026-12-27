#include "render.hpp"

#include "animation/pose.hpp"
#include "video/character.hpp"
#include "video/lights.hpp"
#include "video/model.hpp"
#include "video/picture.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cmath>

namespace vexxed::explorer {
namespace {

void Lines(const Matrix& view, GXColor color, u8 width, bool depth) {
  LoadPlace(view, 0);
  GXSetCurrentMtx(GX_PNMTX0);
  GXSetLineWidth(width, GX_TO_ZERO);
  GXSetCullMode(GX_CULL_NONE);
  GXSetZMode(depth ? GX_TRUE : GX_FALSE, GX_LEQUAL, GX_FALSE);
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  GXSetNumTexGens(0);
  GXSetNumTevStages(1);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetChanMatColor(GX_COLOR0A0, color);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
}

void Point(const Vector& p) { GXPosition3f32(p[0], p[1], p[2]); }

// Aurora's per-frame vertex staging buffer is 5 MiB; cap wireframe edges well inside that budget
// (after solid geometry and UI) so huge levels never overflow the buffer.
constexpr std::size_t kMaxWireEdges = 48000;

void Wireframe(const std::vector<Vector>& positions, const std::vector<std::array<std::size_t, 2>>& edges,
               Matrix view, float radius, std::size_t stride, std::size_t& budget) {
  if (edges.empty() || budget == 0)
    return;
  // Pull slightly forward so the visible edges pass the depth test.
  view[2][3] += radius * 0.003f;
  Lines(view, {100, 212, 255, 155}, 4, true);
  constexpr std::size_t kBatch = 4096;
  const std::size_t step = std::max<std::size_t>(1, stride);
  const std::size_t count = std::min((edges.size() + step - 1) / step, budget);
  for (std::size_t emitted = 0; emitted < count; emitted += kBatch) {
    const std::size_t chunk = std::min(kBatch, count - emitted);
    GXBegin(GX_LINES, GX_VTXFMT0, static_cast<u16>(2 * chunk));
    for (std::size_t k = 0; k < chunk; ++k) {
      const auto& edge = edges[(emitted + k) * step];
      Point(positions[edge[0]]);
      Point(positions[edge[1]]);
    }
    GXEnd();
  }
  budget -= count;
}

void Skeleton(const Character& character, const std::vector<Matrix>& pose, const Matrix& view) {
  Lines(view, {255, 196, 83, 255}, 13, false);
  for (std::size_t i = 0; i < character.bones.size(); ++i) {
    const int parent = character.bones[i].parent;
    if (parent >= 0) {
      GXBegin(GX_LINES, GX_VTXFMT0, 2);
      Point(JointOf(character, pose, parent));
      Point(JointOf(character, pose, i));
      GXEnd();
    }
  }
}

} // namespace

void Viewport::Draw(const Preview& preview, const Framing& framing, const Orbit& camera, float seconds,
                    const Playback* playback) const {
  DrawColor(background, 1);
  GXSetViewport(x * kScreenWidth, y * kScreenHeight, width * kScreenWidth, height * kScreenHeight, 0, 1);
  GXSetScissor(static_cast<u32>(x * kScreenWidth), static_cast<u32>(y * kScreenHeight),
               static_cast<u32>(std::ceil(width * kScreenWidth)), static_cast<u32>(std::ceil(height * kScreenHeight)));
  Mtx44 projection;
  C_MTXPerspective(projection, framing.FieldOfView(aspect, camera.zoom), aspect, framing.radius, 6 * framing.radius);
  projection[0][2] = -2 * camera.panX;
  projection[1][2] = 2 * camera.panY;
  GXSetProjection(projection, GX_PERSPECTIVE);
  const auto view = camera.View(framing.center, framing.Distance());
  if (preview.isLevel) {
    SetLamp();
    Mtx mtx;
    for (int row = 0; row < 3; ++row)
      for (int col = 0; col < 4; ++col)
        mtx[row][col] = view[row][col];
    DrawModels(preview.levelModels, preview.levelCharacters, mtx, seconds);
    if (wire) {
      std::size_t totalEdges = 0;
      for (std::size_t i = 0; i < preview.levelModels.size(); ++i)
        totalEdges += preview.levelModelWire[i].edges.size() * preview.levelModels[i].places.size();
      for (std::size_t i = 0; i < preview.levelCharacters.size(); ++i)
        totalEdges += preview.levelCharacterWire[i].edges.size() * preview.levelCharacters[i].places.size();
      const std::size_t stride = totalEdges > kMaxWireEdges ? (totalEdges + kMaxWireEdges - 1) / kMaxWireEdges : 1;
      std::size_t budget = kMaxWireEdges;
      for (std::size_t i = 0; i < preview.levelModels.size() && budget > 0; ++i)
        for (const auto& place : preview.levelModels[i].places)
          Wireframe(preview.levelModelWire[i].positions, preview.levelModelWire[i].edges,
                    Multiply(view, place), framing.radius, stride, budget);
      for (std::size_t i = 0; i < preview.levelCharacters.size() && budget > 0; ++i)
        for (const auto& place : preview.levelCharacters[i].places)
          Wireframe(preview.levelCharacterWire[i].positions, preview.levelCharacterWire[i].edges,
                    Multiply(view, place), framing.radius, stride, budget);
    }
    SetUpFlatDrawing();
    return;
  }
  const bool animated = playback && playback->Active() && preview.character;
  if (preview.model)
    DrawModel(*preview.model, preview.textures, view, seconds);
  if (preview.character)
    DrawCharacter(*preview.character, animated ? playback->vertices : preview.character->vertices,
                  preview.textures, view, seconds);
  if (wire) {
    const std::size_t totalEdges = preview.edges.size();
    const std::size_t stride = totalEdges > kMaxWireEdges ? (totalEdges + kMaxWireEdges - 1) / kMaxWireEdges : 1;
    std::size_t budget = kMaxWireEdges;
    Wireframe(animated ? playback->positions : preview.positions, preview.edges, view, framing.radius, stride, budget);
  }
  if (bones && preview.character) {
    if (animated)
      Skeleton(*preview.character, playback->bones, view);
    else
      Skeleton(*preview.character, std::vector<Matrix>(preview.character->bones.size(), kNoChange), view);
  }
  SetUpFlatDrawing();
}

} // namespace vexxed::explorer
