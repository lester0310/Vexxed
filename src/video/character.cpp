#include "character.hpp"

#include "camera.hpp"
#include "draw_budget.hpp"
#include "lights.hpp"
#include "material.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <bit>
#include <cstddef>

namespace vexxed {
namespace {

// Returns false if there is no room for them in this frame.
bool SetUpVertices(const Character& character, const std::vector<Character::Vertex>& moved) {
  if (!TakeLists(2 * moved.size() * sizeof(Character::Vertex) + character.coordinates.size() * 8)) // Aurora copies the vertices for both lists
    return false;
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
  return true;
}

} // namespace

void DrawCharacterParts(const Character& character, const std::vector<Character::Vertex>& vertices,
                        const std::vector<Film>& textures, std::span<const Matrix> views, bool transparent, float seconds,
                        float opacity) {
  if (vertices.empty() || views.empty() || !SetUpVertices(character, vertices))
    return;
  GXSetZMode(GX_TRUE, GX_LEQUAL, transparent ? GX_FALSE : GX_TRUE);
  for (const Matrix& view : views) {
    LoadPlace(view, 0);
    for (const Character::Piece& piece : character.pieces) {
      const auto& material = character.materials[piece.material];
      if ((opacity < 1 || material.blending == Character::Blending::Transparent) != transparent)
        continue;
      if (!TakeCommands(piece.commands.size()))
        continue;
      SetUpMaterial(material, textures, seconds, opacity);
      GXCallDisplayList(piece.commands.data(), static_cast<u32>(piece.commands.size()));
    }
  }
}

void DrawCharacterOutline(const Character& character, const std::vector<Character::Vertex>& vertices, const Matrix& view) {
  if (vertices.empty() || !SetUpVertices(character, vertices))
    return;
  LoadPlace(view, 0);
  for (const Character::Piece& piece : character.pieces)
    if (TakeCommands(piece.commands.size()))
      GXCallDisplayList(piece.commands.data(), static_cast<u32>(piece.commands.size()));
}

void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Film>& textures, float degrees, float seconds) {
  Mtx view;
  SetUpCamera(character.low, character.high, degrees, view);
  Matrix matrix;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row], 4, matrix[row].data());
  DrawCharacter(character, vertices, textures, matrix, seconds);
}

void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Film>& textures, const Matrix& matrix, float seconds) {
  GXInvalidateVtxCache(); // the vertices can have changed since the last frame
  SetUpReflections(matrix);
  SetLamp();
  UseLights(LitKind::Character, ChooseLights(LitKind::Character, kNoChange));
  for (const bool transparent : {false, true})
    DrawCharacterParts(character, vertices, textures, {&matrix, 1}, transparent, seconds);
  FinishMaterials();
}

} // namespace vexxed
