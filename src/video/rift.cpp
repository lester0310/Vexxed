#include "rift.hpp"

#include "collision/solid_world.hpp"
#include "video/camera.hpp"
#include "video/model.hpp"
#include "video/picture.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

// Only its depth counts.
void DrawQuad(const std::array<Vector, 4>& corners) {
  GXSetNumTexGens(0);
  GXSetNumTevStages(1);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
  GXSetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);
  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXBegin(GX_QUADS, GX_VTXFMT0, 4);
  for (const Vector& corner : corners)
    GXPosition3f32(corner[0], corner[1], corner[2]);
  GXEnd();
}

} // namespace

bool LimitToFront(const RiftSurface& surface, const Matrix& camera) {
  using namespace vector_math;
  constexpr float kThick = 0.1f; // of the closed rift itself
  const Vector start = Transform(camera, surface.middle + surface.front * kThick), end = Transform(camera, surface.middle + surface.front * (kThick + 1));
  const Vector inward = end - start;
  const float distance = -Dot(inward, start);
  if (distance >= 0)
    return false;
  LimitDrawing(DrawingLimit{inward, distance});
  return true;
}

RiftCut::RiftCut(const std::vector<PlacedModel>& models, const RiftSurface& surface) {
  for (std::size_t i = 0; i < models.size(); ++i)
    if (models[i].places.size() == 1)
      if (ModelCut cut(models[i].model, models[i].places[0], surface.middle, surface.front); !cut.IsEmpty())
        m_cuts.emplace_back(i, std::move(cut));
}

void RiftCut::Swap(std::vector<PlacedModel>& models) {
  for (auto& [number, cut] : m_cuts)
    cut.Swap(models[number].model);
}

bool RiftView::Begin(const std::array<Vector, 4>& corners, const Matrix& through, const Matrix& camera, float farthest, float fieldOfView, Mtx view) {
  constexpr float kNearest = 0.2f; // that of the usual camera
  const auto back = Invert(through);
  if (!back)
    return false;
  float nearest = farthest, most = 0;
  for (std::size_t i = 0; i < 4; ++i) {
    m_corners[i] = Transform(camera, corners[i]);
    nearest = std::min(nearest, -m_corners[i][2]);
    most = std::max(most, -m_corners[i][2]);
  }
  m_fieldOfView = fieldOfView;
  if (most <= kNearest)
    return false; // behind the camera

  // Where it is on the screen. If a part of it is beside or behind the camera, it can be everywhere.
  float left = 0, top = 0, right = kScreenWidth, bottom = kScreenHeight;
  if (nearest > kNearest) {
    const float up = 1 / std::tan(fieldOfView / 2 * (3.14159265f / 180)), side = up / PictureShape();
    float low[2] = {1, 1}, high[2] = {-1, -1};
    for (const Vector& corner : m_corners) {
      const float place[2] = {corner[0] * side / -corner[2], -corner[1] * up / -corner[2]};
      for (int i = 0; i < 2; ++i) {
        low[i] = std::min(low[i], place[i]);
        high[i] = std::max(high[i], place[i]);
      }
    }
    left = std::clamp(std::floor((low[0] + 1) / 2 * kScreenWidth), 0.0f, kScreenWidth);
    right = std::clamp(std::ceil((high[0] + 1) / 2 * kScreenWidth), 0.0f, kScreenWidth);
    top = std::clamp(std::floor((low[1] + 1) / 2 * kScreenHeight), 0.0f, kScreenHeight);
    bottom = std::clamp(std::ceil((high[1] + 1) / 2 * kScreenHeight), 0.0f, kScreenHeight);
    if (right <= left || bottom <= top)
      return false;
  }
  // What is between the camera and the opening in the other level must not be seen.
  // TODO: the original cuts it exactly at the opening; here, a large piece of a model that begins before it is still there.
  SetUpInnerCamera(Multiply(camera, *back), farthest, view, fieldOfView, std::max(nearest, kNearest));
  GXSetScissor(static_cast<u32>(left), static_cast<u32>(top), static_cast<u32>(right - left), static_cast<u32>(bottom - top));
  using namespace vector_math;
  Vector inward = Direction(Cross(m_corners[1] - m_corners[0], m_corners[3] - m_corners[0]), {0, 0, -1});
  float distance = -Dot(inward, m_corners[0]);
  if (distance > 0) { // the camera is on the outer side
    inward = inward * -1;
    distance = -distance;
  }
  LimitDrawing(DrawingLimit{inward, distance});
  return true;
}

void RiftView::End(float farthest) {
  LimitDrawing(std::nullopt);
  std::array<u32, 4> scissor;
  GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
  SetUpFlatDrawing();
  GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
  GXSetColorUpdate(GX_FALSE);
  constexpr float kFarthest = -1; // of what SetUpFlatDrawing shows
  DrawQuad({{{-2000, -2000, kFarthest}, {3000, -2000, kFarthest}, {3000, 3000, kFarthest}, {-2000, 3000, kFarthest}}});
  Mtx view;
  SetUpInnerCamera(kNoChange, farthest, view, m_fieldOfView);
  GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
  std::array<Vector, 4> corners = m_corners;
  for (Vector& corner : corners)
    for (float& part : corner)
      part *= 0.995f; // a little before the model of the rift, which is a closed door
  DrawQuad(corners);
  GXSetColorUpdate(GX_TRUE);
}

} // namespace vexxed
