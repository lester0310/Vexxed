#include "character.hpp"

#include "camera.hpp"
#include "draw_budget.hpp"
#include "lights.hpp"
#include "material.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <deque>

namespace vexxed {
namespace {

// The vertices also say which bones move them, which the graphics chip does not need. Aurora would copy all of that
// twice, so the places and directions are put in lists of their own. They stay until the frame has been drawn.
struct Lists {
  std::vector<std::array<float, 3>> positions, normals;
};

class FrameLists {
public:
  // The same vertices as in the call before give the same lists, which Aurora then does not copy again.
  const Lists& Of(const std::vector<Character::Vertex>& moved) {
    if (m_frame != DrawnFrame()) {
      m_frame = DrawnFrame();
      m_used = 0;
      Forget();
    }
    if (moved.data() == m_last && m_used > 0 && m_all[m_used - 1].positions.size() == moved.size())
      return m_all[m_used - 1];
    if (m_used == m_all.size())
      m_all.emplace_back();
    Lists& lists = m_all[m_used++];
    lists.positions.resize(moved.size());
    lists.normals.resize(moved.size());
    for (std::size_t i = 0; i < moved.size(); ++i) {
      lists.positions[i] = moved[i].position;
      lists.normals[i] = moved[i].normal;
    }
    m_last = moved.data();
    return lists;
  }

  // The vertices have changed.
  void Forget() { m_last = nullptr; }

private:
  std::deque<Lists> m_all; // adding to it leaves the others where they are
  std::size_t m_used = 0;
  const Character::Vertex* m_last = nullptr;
  unsigned m_frame = 0;
};

FrameLists g_lists;

// Returns false if there is no room for them in this frame.
bool SetUpVertices(const Character& character, const std::vector<Character::Vertex>& moved) {
  constexpr std::size_t kStride = sizeof(std::array<float, 3>);
  if (!TakeLists(2 * moved.size() * kStride + character.coordinates.size() * 8))
    return false;
  const Lists& lists = g_lists.Of(moved);
  constexpr auto kFormat = static_cast<GXVtxFmt>(Character::kVertexFormat);
  constexpr bool kLittleEndian = std::endian::native == std::endian::little;
  GXClearVtxDesc();
  for (const GXAttr value : {GX_VA_POS, GX_VA_NRM, GX_VA_TEX0})
    GXSetVtxDesc(value, GX_INDEX16);
  GXSetVtxAttrFmt(kFormat, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(kFormat, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  const auto list = [&](GXAttr value, const std::vector<std::array<float, 3>>& data) {
    GXSetArray(value, data.data(), static_cast<u32>(data.size() * kStride), static_cast<u8>(kStride), kLittleEndian);
  };
  list(GX_VA_POS, lists.positions);
  list(GX_VA_NRM, lists.normals);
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
  g_lists.Forget();
  SetUpReflections(matrix);
  SetLamp();
  UseLights(LitKind::Character, ChooseLights(LitKind::Character, kNoChange));
  for (const bool transparent : {false, true})
    DrawCharacterParts(character, vertices, textures, {&matrix, 1}, transparent, seconds);
  FinishMaterials();
}

} // namespace vexxed
