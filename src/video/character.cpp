#include "character.hpp"

#include "camera.hpp"
#include "material.hpp"

#include <dolphin/gx.h>

#include <bit>
#include <cstddef>
#include <initializer_list>

namespace vexxed {
namespace {

// Characters have no light stored in them, as they move through the levels. Until the game's own lights
// work, this lamp to the upper left of the camera shows their shape.
void SetUpLamp() {
  GXLightObj lamp;
  GXInitLightPos(&lamp, -5000, 8000, 10000);
  GXInitLightAttn(&lamp, 1, 0, 0, 1, 0, 0);
  GXInitLightColor(&lamp, GXColor{150, 150, 150, 255});
  GXLoadLightObjImm(&lamp, GX_LIGHT0);
  GXSetNumChans(1);
  GXSetChanAmbColor(GX_COLOR0A0, GXColor{130, 130, 130, 255});
  GXSetChanMatColor(GX_COLOR0A0, GXColor{255, 255, 255, 255});
  GXSetChanCtrl(GX_COLOR0, GX_TRUE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT0, GX_DF_CLAMP, GX_AF_NONE);
  GXSetChanCtrl(GX_ALPHA0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
}

void SetUpVertices(const Character& character, const std::vector<Character::Vertex>& moved) {
  constexpr auto kFormat = static_cast<GXVtxFmt>(Character::kVertexFormat);
  constexpr bool kLittleEndian = std::endian::native == std::endian::little;
  constexpr std::size_t kStride = sizeof(Character::Vertex);
  static_assert(kStride < 256);
  GXClearVtxDesc();
  for (const GXAttr value : {GX_VA_POS, GX_VA_NRM, GX_VA_TEX0})
    GXSetVtxDesc(value, GX_INDEX16);
  GXSetVtxAttrFmt(kFormat, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  const auto* vertices = reinterpret_cast<const std::uint8_t*>(moved.data());
  const std::size_t size = moved.size() * kStride;
  const auto list = [&](GXAttr value, std::size_t start) {
    GXSetArray(value, vertices + start, static_cast<u32>(size - start), static_cast<u8>(kStride), kLittleEndian);
  };
  list(GX_VA_POS, offsetof(Character::Vertex, position));
  list(GX_VA_NRM, offsetof(Character::Vertex, normal));
  GXSetArray(GX_VA_TEX0, character.coordinates.data(), static_cast<u32>(character.coordinates.size() * 8), 8, kLittleEndian);
  GXInvalidateVtxCache(); // the vertices can have changed since the last frame
}

} // namespace

void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Texture>& textures, float degrees) {
  if (vertices.empty())
    return;
  Mtx view;
  SetUpCamera(character.low, character.high, degrees, view);
  SetUpLamp();
  SetUpVertices(character, vertices);
  for (const bool transparent : {false, true}) {
    GXSetZMode(GX_TRUE, GX_LEQUAL, transparent ? GX_FALSE : GX_TRUE);
    for (const Character::Piece& piece : character.pieces) {
      const auto& material = character.materials[piece.material];
      if ((material.blending == Character::Blending::Transparent) != transparent)
        continue;
      SetUpMaterial(material, textures);
      GXCallDisplayList(piece.commands.data(), static_cast<u32>(piece.commands.size()));
    }
  }
  FinishMaterials();
}

} // namespace vexxed
