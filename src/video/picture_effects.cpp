#include "picture_effects.hpp"

#include "picture.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vexxed {
namespace {

constexpr auto kWidth = static_cast<u16>(kScreenWidth), kHeight = static_cast<u16>(kScreenHeight);

// Keeps the picture as it is now. Aurora only uses the address of `name`.
void CopyPicture(std::uint8_t& name) {
  GXSetTexCopySrc(0, 0, kWidth, kHeight);
  GXSetTexCopyDst(kWidth, kHeight, GX_TF_RGBA8, GX_FALSE);
  GXCopyTex(&name, GX_FALSE);
}

// What is drawn next, in triangles, shows that picture, multiplied by `color`.
void UsePicture(std::uint8_t& name, const Vector& color, std::uint8_t opacity) {
  GXTexObj picture;
  GXInitTexObj(&picture, &name, kWidth, kHeight, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
  GXInitTexObjLOD(&picture, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);

  SetUpFlatDrawing();
  GXLoadTexObj(&picture, GX_TEXMAP0);
  GXSetNumTexGens(1);
  GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
  GXSetNumTevStages(1);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_MODULATE);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  const auto byte = [&](std::size_t i) { return static_cast<u8>(std::clamp(color[i], 0.0f, 1.0f) * 255); };
  GXSetChanMatColor(GX_COLOR0A0, GXColor{byte(0), byte(1), byte(2), opacity});

  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

} // namespace

void UseFinishedPicture(const Vector& color, std::uint8_t opacity) {
  static std::uint8_t name;
  CopyPicture(name);
  UsePicture(name, color, opacity);
}

namespace {

// CMotionBlurFullscreenEffectPS2::Display: the last picture lies over the new one, and both together are the next last one.
void DrawTraces(float strength, float passed) {
  static std::uint8_t last;
  static bool hasLast = false;
  if (strength <= 0) {
    hasLast = false;
    return;
  }
  if (hasLast) {
    const float opacity = std::pow(std::min(strength, 1.0f), passed * 60); // the same at each frame rate
    UsePicture(last, {1, 1, 1}, static_cast<std::uint8_t>(opacity * 255));
    const float side = SideWidth();
    const auto point = [&](float right, float down) {
      GXPosition3f32(right * (kScreenWidth + 2 * side) - side, down * kScreenHeight, 0);
      GXTexCoord2f32(right, down);
    };
    GXBegin(GX_TRIANGLES, GX_VTXFMT0, 6);
    point(0, 0), point(1, 0), point(1, 1);
    point(0, 0), point(1, 1), point(0, 1);
    GXEnd();
  }
  CopyPicture(last);
  hasLast = true;
}

void DrawWaterWarp(const WaterWarp& warp) {
  UseFinishedPicture(warp.Color(), 255);
  constexpr std::size_t kCells = WaterWarp::kSide - 1;
  const float side = SideWidth(), width = kScreenWidth + 2 * side;
  const auto point = [&](std::size_t row, std::size_t column) {
    const auto [u, v] = warp.PartAt(row, column);
    GXPosition3f32(width * static_cast<float>(column) / kCells - side, kScreenHeight * static_cast<float>(row) / kCells, 0);
    GXTexCoord2f32(u, v);
  };
  GXBegin(GX_TRIANGLES, GX_VTXFMT0, kCells * kCells * 6);
  for (std::size_t row = 0; row < kCells; ++row)
    for (std::size_t column = 0; column < kCells; ++column) {
      point(row, column), point(row, column + 1), point(row + 1, column + 1);
      point(row, column), point(row + 1, column + 1), point(row + 1, column);
    }
  GXEnd();
}

// Eight times, each turned a little further and a quarter as strong
void DrawRadialBlur(const Vector& color) {
  UseFinishedPicture(color, 64);
  constexpr int kTimes = 8;
  const float side = SideWidth(), width = kScreenWidth + 2 * side;
  GXBegin(GX_TRIANGLES, GX_VTXFMT0, kTimes * 6);
  for (int i = 0; i < kTimes; ++i) {
    const float angle = (-3 + 6 * static_cast<float>(i) / kTimes) * 3.14159265f / 180;
    const float sine = std::sin(angle), cosine = std::cos(angle);
    const auto point = [&](float right, float down) { // -1 or 1. The original turns the places in the picture as if it were a square.
      const float x = right * width / kScreenWidth / 2, y = down / 2;
      GXPosition3f32((right + 1) / 2 * width - side, (down + 1) / 2 * kScreenHeight, 0);
      GXTexCoord2f32(0.5f + (x * cosine - y * sine) * kScreenWidth / width, 0.5f + x * sine + y * cosine);
    };
    point(-1, -1), point(1, -1), point(1, 1);
    point(-1, -1), point(1, 1), point(-1, 1);
  }
  GXEnd();
}

// Soft additive highlight bloom: squares the scene color via TEV so dark regions contribute little
// and bright lights/claws/hearts/sky glow outward across 8 offset taps (4 inner cardinal + 4 outer diagonal).
void DrawBloom(int level) {
  if (level <= 0)
    return;
  static std::uint8_t name;
  CopyPicture(name);
  GXTexObj picture;
  GXInitTexObj(&picture, &name, kWidth, kHeight, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
  GXInitTexObjLOD(&picture, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);

  SetUpFlatDrawing();
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR);
  GXLoadTexObj(&picture, GX_TEXMAP0);
  GXSetNumTexGens(1);
  GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  const u8 opacity = level >= 2 ? 32 : 18;
  GXSetChanMatColor(GX_COLOR0A0, GXColor{255, 255, 255, opacity});

  // Stage 0: highlight extraction (TEX * TEX), alpha = 1
  GXSetNumTevStages(2);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
  GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_TEXC, GX_CC_ZERO);
  GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO);
  GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  // Stage 1: pass squared color, scale alpha by mat color opacity
  GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
  GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
  GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);

  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

  const float inner = level >= 2 ? 0.008f : 0.005f;
  const float outer = level >= 2 ? 0.014f : 0.009f;
  const float offsets[8][2] = {{inner, 0}, {-inner, 0}, {0, inner}, {0, -inner},
                               {outer, outer}, {-outer, outer}, {outer, -outer}, {-outer, -outer}};
  const float side = SideWidth(), width = kScreenWidth + 2 * side;
  GXBegin(GX_TRIANGLES, GX_VTXFMT0, 8 * 6);
  for (const auto& [du, dv] : offsets) {
    const auto point = [&](float right, float down) {
      GXPosition3f32(right * width - side, down * kScreenHeight, 0);
      GXTexCoord2f32(right + du, down + dv);
    };
    point(0, 0), point(1, 0), point(1, 1);
    point(0, 0), point(1, 1), point(0, 1);
  }
  GXEnd();
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
}

} // namespace

void DrawPictureEffects(const PictureEffects& effects, float passed, bool hasBlur, int bloom) {
  if (effects.Water().IsOn())
    DrawWaterWarp(effects.Water());
  if (hasBlur && effects.Blur())
    DrawRadialBlur(*effects.Blur());
  DrawTraces(hasBlur ? effects.Traces() : 0, passed);
  DrawBloom(bloom);
}

} // namespace vexxed
