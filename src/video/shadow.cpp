#include "shadow.hpp"

#include "character.hpp"
#include "files/vector.hpp"
#include "fog.hpp"
#include "material.hpp"
#include "model.hpp"

#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace vexxed {
namespace {

u16 g_size = 480; // the original has 240, for a picture with 480 lines
constexpr u8 kGray = 153;  // of 255: the original writes 150, but only keeps 16 different values
constexpr u32 kPlaceMatrix = GX_TEXMTX8;
constexpr GXLightID kLamp = GX_LIGHT7; // the lights of the level are the first four

struct {
  std::optional<ShadowView> view;
  GXTexObj picture;
} shadow;

// He is drawn with a single colour, and all else that the chip could do is switched off.
void SetUpOutline(const ShadowView& view) {
  constexpr float kNear = 1, kFar = 1000;
  Mtx44 projection = {};
  projection[0][0] = projection[1][1] = view.stretch;
  projection[2][2] = -kNear / (kFar - kNear);
  projection[2][3] = -kFar * kNear / (kFar - kNear);
  projection[3][2] = -1;
  GXSetProjection(projection, GX_PERSPECTIVE);
  GXSetViewport(0, 0, g_size, g_size, 0, 1);
  // The edge stays empty, because it is what is seen beside the picture. GXSetScissor only knows places up to 1705.
  GXSetScissorRender(4, 4, g_size - 8u, g_size - 8u);

  UseFog(FogUse::None);
  GXSetNumChans(0);
  GXSetNumTexGens(0);
  GXSetNumTevStages(1);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR_NULL);
  GXSetTevColor(GX_TEVREG0, GXColor{kGray, kGray, kGray, 255});
  GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0);
  GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
  GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  FinishMaterials();
  GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
  GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
  GXSetCullMode(GX_CULL_NONE);
}

// CPS2ShadowManager's light, near him. It decides how strong the shadow is: weaker far below him, and only on what looks
// towards the light. The chip calculates it for the corners of the triangles, so on large ones the shadow is hardly there.
void SetUpLamp(const ShadowView& view, const Matrix& camera) {
  const Vector position = Transform(camera, view.lamp);
  Vector direction{};
  for (std::size_t row = 0; row < 3; ++row)
    direction[row] = vector_math::Dot({camera[row][0], camera[row][1], camera[row][2]}, view.direction);
  GXLightObj lamp;
  GXInitLightColor(&lamp, GXColor{255, 255, 255, 255});
  GXInitLightPos(&lamp, position[0], position[1], position[2]);
  GXInitLightDir(&lamp, direction[0], direction[1], direction[2]);
  GXInitLightSpot(&lamp, 89.5f, GX_SP_FLAT);
  GXInitLightDistAttn(&lamp, 1, 0.025f, GX_DA_STEEP);
  GXLoadLightObjImm(&lamp, kLamp);
  GXSetChanAmbColor(GX_COLOR1A1, GXColor{0, 0, 0, 0});
  GXSetChanMatColor(GX_COLOR1A1, GXColor{255, 255, 255, 255});
  GXSetChanCtrl(GX_COLOR1, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetChanCtrl(GX_ALPHA1, GX_TRUE, GX_SRC_REG, GX_SRC_REG, kLamp, GX_DF_CLAMP, GX_AF_SPOT);
}

} // namespace

void SetShadowLines(int lines) { g_size = static_cast<u16>(lines); }

void DrawShadow(const PlacedCharacter& character, const ShadowView& view, const Mtx camera) {
  std::array<f32, 7> projection;
  std::array<f32, 6> viewport;
  std::array<u32, 4> scissor;
  GXGetProjectionv(projection.data());
  GXGetViewportv(viewport.data());
  GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);

  GXCreateFrameBuffer(g_size, g_size);
  SetUpOutline(view);
  GXInvalidateVtxCache();
  for (const Matrix& place : character.places)
    DrawCharacterOutline(character.character, character.vertices, Multiply(view.toLight, place));
  static std::uint8_t name; // Aurora only uses its address, as the name of the picture
  GXSetTexCopySrc(0, 0, g_size, g_size);
  GXSetTexCopyDst(g_size, g_size, GX_CTF_R8, GX_FALSE);
  GXCopyTex(&name, GX_FALSE);
  GXRestoreFrameBuffer();
  GXInitTexObj(&shadow.picture, &name, g_size, g_size, GX_TF_I8, GX_CLAMP, GX_CLAMP, GX_FALSE);
  GXInitTexObjLOD(&shadow.picture, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);

  GXSetProjectionv(projection.data());
  GXSetViewport(viewport[0], viewport[1], viewport[2], viewport[3], viewport[4], viewport[5]);
  GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
  Matrix toCamera;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(camera[row], 4, toCamera[row].data());
  SetUpLamp(view, toCamera);
  shadow.view = view;
}

void HideShadow() { shadow.view.reset(); }

std::optional<ViewArea> ShadowArea(const Matrix& place) {
  if (!shadow.view)
    return std::nullopt;
  return ViewArea(shadow.view->stretch, 0, shadow.view->stretch, 0, Multiply(shadow.view->toLight, place));
}

void LoadShadowPlace(const Matrix& place) {
  const Matrix matrix = Multiply(shadow.view->ToPicture(), place);
  Mtx loaded;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(matrix[row].data(), 4, loaded[row]);
  GXLoadTexMtxImm(loaded, kPlaceMatrix, GX_MTX3x4);
}

void UseShadowPicture(int texturePlace) {
  GXLoadTexObj(&shadow.picture, static_cast<GXTexMapID>(texturePlace));
  GXSetTexCoordGen(static_cast<GXTexCoordID>(texturePlace), GX_TG_MTX3x4, GX_TG_POS, kPlaceMatrix);
}

} // namespace vexxed
