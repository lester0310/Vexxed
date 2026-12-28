#include "picture_effects.hpp"

#include "picture.hpp"

#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vexxed {
namespace {

constexpr auto kHeight = static_cast<u16>(kScreenHeight);
u16 Width() { return static_cast<u16>(ScreenColumns()); } // of the whole screen

// Keeps the picture as it is now. Aurora only uses the address of `name`.
void CopyPicture(std::uint8_t& name) {
  GXSetTexCopySrc(0, 0, Width(), kHeight);
  GXSetTexCopyDst(Width(), kHeight, GX_TF_RGBA8, GX_FALSE);
  GXCopyTex(&name, GX_FALSE);
}

// What is drawn next, in triangles, shows that picture, multiplied by `color`.
void UsePicture(std::uint8_t& name, const Vector& color, std::uint8_t opacity) {
  GXTexObj picture;
  GXInitTexObj(&picture, &name, Width(), kHeight, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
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

// The glow around what is bright. The bright parts of the picture are made small and blurred in steps, and then added to it.
constexpr u16 kGlowHeight = kHeight / 2; // of the first step; each next one is half as large
constexpr u8 kBrightness = 150;                                   // what is darker than this does not glow

struct GlowStep {
  std::uint8_t name; // Aurora only uses the address
  u16 width, height;
};

// Draws a picture over all of what is drawn into, as four that are moved by `spread` of it and averaged, times `strength`.
// `isAdded`: to what is there; else it replaces that. `isBright`: only what is bright of it, twice as strong.
void DrawGlowPicture(std::uint8_t& name, u16 width, u16 height, float spreadRight, float spreadDown, float strength, bool isAdded, bool isBright) {
  GXTexObj picture;
  GXInitTexObj(&picture, &name, width, height, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
  GXInitTexObjLOD(&picture, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
  GXLoadTexObj(&picture, GX_TEXMAP0);
  GXSetNumTexGens(1);
  GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetChanMatColor(GX_COLOR0A0, GXColor{255, 255, 255, static_cast<u8>(std::lround(strength * 255 / 4))});
  GXSetNumTevStages(1);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevKColor(GX_KCOLOR0, GXColor{kBrightness, kBrightness, kBrightness, 255});
  GXSetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0);
  GXSetTevColorIn(GX_TEVSTAGE0, isBright ? GX_CC_KONST : GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
  GXSetTevColorOp(GX_TEVSTAGE0, isBright ? GX_TEV_SUB : GX_TEV_ADD, GX_TB_ZERO, isBright ? GX_CS_SCALE_2 : GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
  GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);

  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

  const float side = SideWidth(), across = kScreenWidth + 2 * side;
  for (int i = 0; i < 4; ++i) {
    const float du = (i & 1) != 0 ? spreadRight : -spreadRight, dv = (i & 2) != 0 ? spreadDown : -spreadDown;
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, isAdded || i > 0 ? GX_BL_ONE : GX_BL_ZERO, GX_LO_CLEAR);
    const auto point = [&](float right, float down) {
      GXPosition3f32(right * across - side, down * kScreenHeight, 0);
      GXTexCoord2f32(right + du, down + dv);
    };
    GXBegin(GX_TRIANGLES, GX_VTXFMT0, 6);
    point(0, 0), point(1, 0), point(1, 1);
    point(0, 0), point(1, 1), point(0, 1);
    GXEnd();
  }
}

// What is drawn next goes into an own picture of the size of `step`, which EndGlowStep keeps.
void BeginGlowStep(const GlowStep& step) {
  GXCreateFrameBuffer(step.width, step.height);
  SetUpFlatDrawing();
  GXSetViewport(0, 0, step.width, step.height, 0, 1);
  GXSetScissor(0, 0, step.width, step.height);
}

void EndGlowStep(GlowStep& step) {
  GXSetTexCopySrc(0, 0, step.width, step.height);
  GXSetTexCopyDst(step.width, step.height, GX_TF_RGBA8, GX_FALSE);
  GXCopyTex(&step.name, GX_FALSE);
  GXRestoreFrameBuffer();
}

void DrawBloom(int level) {
  if (level <= 0)
    return;
  static std::uint8_t half;
  static GlowStep down[3] = {{0, 0, kGlowHeight}, {0, 0, kGlowHeight / 2}, {0, 0, kGlowHeight / 4}};
  static GlowStep up[2] = {{0, 0, kGlowHeight}, {0, 0, kGlowHeight / 2}};
  const u16 width = Width(), glowWidth = width / 2;
  for (int i = 0; i < 3; ++i)
    down[i].width = static_cast<u16>(glowWidth >> i);
  for (int i = 0; i < 2; ++i)
    up[i].width = static_cast<u16>(glowWidth >> i);

  // The picture at half of its lines and columns: each pixel of it is the average of four.
  GXSetTexCopySrc(0, 0, width, kHeight);
  GXSetTexCopyDst(width / 2, kHeight / 2, GX_TF_RGBA8, GX_FALSE);
  GXCopyTex(&half, GX_FALSE);

  BeginGlowStep(down[0]);
  DrawGlowPicture(half, width / 2, kHeight / 2, 0.25f / down[0].width, 0.25f / down[0].height, 1, false, true);
  EndGlowStep(down[0]);
  if (level == 1) {
    // Low bloom: 1 extra downsample pass (2 FBO switches total vs 5 on High) for low-end / mobile GPUs.
    BeginGlowStep(down[1]);
    DrawGlowPicture(down[0].name, down[0].width, down[0].height, 0.5f / down[1].width, 0.5f / down[1].height, 1, false, false);
    EndGlowStep(down[1]);
    SetUpFlatDrawing();
    DrawGlowPicture(down[1].name, down[1].width, down[1].height, 0.5f / down[1].width, 0.5f / down[1].height, 0.7f, true, false);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    return;
  }
  for (int i = 1; i < 3; ++i) {
    BeginGlowStep(down[i]);
    DrawGlowPicture(down[i - 1].name, down[i - 1].width, down[i - 1].height, 0.5f / down[i].width, 0.5f / down[i].height, 1, false, false);
    EndGlowStep(down[i]);
  }
  // Back up: each step is mixed with the wider glow of the smaller one. Their parts make one, so that the sizes do not add up.
  for (int i = 1; i >= 0; --i) {
    GlowStep& smaller = i == 1 ? down[2] : up[1];
    BeginGlowStep(up[i]);
    DrawGlowPicture(down[i].name, down[i].width, down[i].height, 0, 0, 0.5f, false, false);
    DrawGlowPicture(smaller.name, smaller.width, smaller.height, 0.5f / smaller.width, 0.5f / smaller.height, 0.5f, true, false);
    EndGlowStep(up[i]);
  }

  SetUpFlatDrawing();
  DrawGlowPicture(up[0].name, up[0].width, up[0].height, 0.5f / up[0].width, 0.5f / up[0].height, 1.2f, true, false);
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
