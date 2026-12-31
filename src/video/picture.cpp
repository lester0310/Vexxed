#include "picture.hpp"

#include <aurora/aurora.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>
#include <dolphin/mtx.h>
#include <dolphin/vi.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace vexxed {

namespace {

constexpr float kShape = kScreenWidth / kScreenHeight;
float g_shape = kShape;
float g_wanted = 0; // see SetPictureShape
float g_columns = kScreenWidth;
float g_clipTop = 0, g_clipBottom = kScreenHeight;
GXAnisotropy g_samples = GX_ANISO_1;
// Aurora has room for 10. A picture of 1024 points has an 11th level, a single point, which would be written over other memory.
constexpr std::uint32_t kMostLevels = 10;

// Aurora knows a texture by its GXTexObj. For a new one, it reads all of the pixels again to find out whether
// it has seen them before, so each is made only once.
struct Object {
  const void* data;
  std::uint16_t width, height;
  Texture::Format format;
  std::uint32_t levels;
  GXTexWrapMode wrap;
  float sharper;
  GXAnisotropy samples;
  GXTexObj object;
};

GXTexObj MakeObject(const Texture& texture, GXTexWrapMode wrap, float sharper) {
  GXTexObj object;
  GXInitTexObj(&object, texture.pixels.data(), texture.width, texture.height, static_cast<GXTexFmt>(texture.format),
               wrap, wrap, texture.levels > 1);
  if (texture.levels > 1)
    GXInitTexObjLOD(&object, GX_LIN_MIP_LIN, GX_LINEAR, 0, static_cast<float>(std::min(texture.levels, kMostLevels) - 1), -sharper, GX_FALSE, GX_FALSE,
                    g_samples);
  return object;
}

} // namespace

struct TextureObjects {
  std::vector<Object> all; // one for each way it has been drawn
};

void FitToWindow() {
  const AuroraWindowSize window = aurora_get_window_size();
  if (window.native_fb_width == 0 || window.native_fb_height == 0)
    return; // hidden
  const float shape = static_cast<float>(window.native_fb_width) / static_cast<float>(window.native_fb_height);
  const bool isStretched = g_wanted == 0 && shape > kShape;
  // For a shape of its own, the screen of the chip gets that shape, and Aurora puts the bars around it. GXSetScissor only knows
  // places up to 1705.
  const float columns = g_wanted == 0 ? kScreenWidth : std::min(std::round(kScreenHeight * g_wanted), 1704.0f);
  if (columns != g_columns) {
    GXRenderModeObj mode{};
    mode.fbWidth = static_cast<u16>(columns);
    mode.efbHeight = static_cast<u16>(kScreenHeight);
    VIConfigure(&mode);
    g_columns = columns;
  }
  AuroraSetViewportPolicy(isStretched ? AURORA_VIEWPORT_STRETCH : AURORA_VIEWPORT_FIT);
  g_shape = isStretched ? shape : columns / kScreenHeight;
  UseWholeScreen(); // the last frame has left that of another shape
}

float ScreenColumns() { return g_columns; }

void UseWholeScreen() {
  GXSetViewport(0, 0, g_columns, kScreenHeight, 0, 1);
  GXSetScissor(0, static_cast<u32>(g_clipTop), static_cast<u32>(g_columns), static_cast<u32>(g_clipBottom - g_clipTop));
}

void ClipFlatDrawing(float top, float bottom) {
  g_clipTop = std::clamp(top, 0.0f, kScreenHeight);
  g_clipBottom = std::clamp(bottom, g_clipTop, kScreenHeight);
}

void SetPictureShape(float shape) { g_wanted = shape; }
void SetTextureSamples(int samples) { g_samples = samples >= 16 ? GX_ANISO_4 : samples >= 8 ? GX_ANISO_2 : GX_ANISO_1; } // Aurora: all, half, 1

float PictureShape() { return g_shape; }
float SideWidth() { return kScreenWidth * (g_shape / kShape - 1) / 2; }

Rectangle WindowOnScreen() {
  const AuroraWindowSize window = aurora_get_window_size();
  if (window.native_fb_width == 0 || window.native_fb_height == 0)
    return {0, 0, kScreenWidth, kScreenHeight};
  const float shape = static_cast<float>(window.native_fb_width) / static_cast<float>(window.native_fb_height);
  const float height = std::max(kScreenHeight, kScreenHeight * g_shape / shape), width = height * shape; // the picture touches two of its sides
  return {(kScreenWidth - width) / 2, (kScreenHeight - height) / 2, (kScreenWidth + width) / 2, (kScreenHeight + height) / 2};
}

Rectangle FitOnScreen(const Texture& texture) {
  const float scale = std::min(kScreenWidth / texture.width, kScreenHeight / texture.height);
  const float left = (kScreenWidth - texture.width * scale) / 2;
  const float top = (kScreenHeight - texture.height * scale) / 2;
  return {left, top, kScreenWidth - left, kScreenHeight - top};
}

void SetUpFlatDrawing() {
  // Pixels are the unit: (0, 0) is the top left corner of the 4:3 part in the middle.
  const float middle = kShape / g_shape; // how much of the width that part has
  Mtx44 projection = {{2.0f / kScreenWidth * middle, 0, 0, -middle}, {0, -2.0f / kScreenHeight, 0, 1}, {0, 0, -1, -1}, {0, 0, 0, 1}};
  Mtx position = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
  GXSetProjection(projection, GX_ORTHOGRAPHIC);
  GXLoadPosMtxImm(position, GX_PNMTX0);
  GXSetCurrentMtx(GX_PNMTX0);
  UseWholeScreen();
  GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
  GXSetCullMode(GX_CULL_NONE);
}

void UseTexture(const Texture& texture, int place, bool repeat, float sharper) {
  const GXTexWrapMode wrap = repeat ? GX_REPEAT : GX_CLAMP;
  const auto map = static_cast<GXTexMapID>(place);
  if (texture.isRewritten) { // a new one, so that Aurora takes what has been written last
    GXTexObj object = MakeObject(texture, wrap, sharper);
    GXLoadTexObj(&object, map);
    return;
  }
  if (!texture.drawn)
    texture.drawn = std::make_shared<TextureObjects>();
  auto& all = texture.drawn->all;
  auto found = std::find_if(all.begin(), all.end(), [&](const Object& one) {
    return one.data == texture.pixels.data() && one.width == texture.width && one.height == texture.height &&
           one.format == texture.format && one.levels == texture.levels && one.wrap == wrap && one.sharper == sharper &&
           one.samples == g_samples;
  });
  if (found == all.end()) {
    all.push_back({texture.pixels.data(), texture.width, texture.height, texture.format, texture.levels, wrap, sharper,
                   g_samples, MakeObject(texture, wrap, sharper)});
    found = all.end() - 1;
  }
  GXLoadTexObj(&found->object, map);
}

void UseTexture(const Texture& texture) {
  UseTexture(texture, 0, false);
  GXSetNumTexGens(1);
  GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
  GXSetNumTevStages(1);
}

namespace {

u8 ToByte(float part) { return static_cast<u8>(std::clamp(part, 0.0f, 1.0f) * 255); }

// What is drawn next has this color, or makes a texture weaker with it.
void UseColor(const Vector& color, float strength) {
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetChanMatColor(GX_COLOR0A0, GXColor{ToByte(color[0]), ToByte(color[1]), ToByte(color[2]), ToByte(strength)});
}

} // namespace

void DrawPicture(const Texture& texture, const Rectangle& place) { DrawPicture(texture, place, {0, 0, 1, 1}, 1); }

void DrawPicture(const Texture& texture, const Rectangle& place, const Rectangle& part, float opacity, const Vector& color) {
  DrawTurnedPicture(texture, place, part, 0, opacity, color);
}

void DrawTurnedPicture(const Texture& texture, const Rectangle& place, const Rectangle& part, float turn, float opacity, const Vector& color) {
  const float middleX = (place.left + place.right) / 2, middleY = (place.top + place.bottom) / 2, c = std::cos(turn), s = std::sin(turn);
  const auto corner = [&](float x, float y, float u, float v) {
    const float dx = x - middleX, dy = y - middleY;
    GXPosition3f32(middleX + dx * c - dy * s, middleY + dx * s + dy * c, 0);
    GXTexCoord2f32(u, v);
  };
  SetUpFlatDrawing();
  UseTexture(texture);
  UseColor(color, opacity);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_MODULATE);

  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  GXBegin(GX_QUADS, GX_VTXFMT0, 4);
  corner(place.left, place.top, part.left, part.top);
  corner(place.right, place.top, part.right, part.top);
  corner(place.right, place.bottom, part.right, part.bottom);
  corner(place.left, place.bottom, part.left, part.bottom);
  GXEnd();
}

namespace {

// After SetUpFlatDrawing
void FillBox(const Vector& color, float strength, const Rectangle& place, float z = 0) {
  GXSetNumTexGens(0);
  GXSetNumTevStages(1);
  UseColor(color, strength);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);

  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXBegin(GX_QUADS, GX_VTXFMT0, 4);
  GXPosition3f32(place.left, place.top, z);
  GXPosition3f32(place.right, place.top, z);
  GXPosition3f32(place.right, place.bottom, z);
  GXPosition3f32(place.left, place.bottom, z);
  GXEnd();
}

// Also the sides of a wide window
Rectangle WholeWindow() {
  const float side = SideWidth() + 1;
  return {-side, 0, kScreenWidth + side, kScreenHeight};
}

} // namespace

void Brighten(float factor) {
  if (factor <= 1)
    return;
  // Adds a part of what is there to it.
  const float part = std::min(factor - 1, 1.0f);
  SetUpFlatDrawing();
  GXSetBlendMode(GX_BM_BLEND, GX_BL_DSTCLR, GX_BL_ONE, GX_LO_CLEAR);
  FillBox({part, part, part}, 1, WholeWindow());
}

void ClearDepth() {
  constexpr float kFarthest = -0.9999f;
  SetUpFlatDrawing();
  GXSetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);
  GXSetColorUpdate(GX_FALSE);
  FillBox({0, 0, 0}, 1, WholeWindow(), kFarthest);
  GXSetColorUpdate(GX_TRUE);
  GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
}

void DrawColor(const Vector& color, float strength) { DrawBox(color, strength, WholeWindow()); }

void DrawBox(const Vector& color, float strength, const Rectangle& place) {
  SetUpFlatDrawing();
  FillBox(color, strength, place);
}

} // namespace vexxed
