#include "shine.hpp"

#include "collision/solid_world.hpp"
#include "material.hpp"
#include "picture.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace vexxed {
namespace {

std::vector<Shine> g_shines;

// How strong the light is, from the middle to the edge. The product of this for the way along the ground and for the way up is the
// same as for the whole distance, so two pictures are enough for a ball.
float Strength(float distance) {
  constexpr float kFall = 4;
  const float edge = std::exp(-kFall);
  return std::max(std::exp(-kFall * distance * distance) - edge, 0.0f) / (1 - edge);
}

// `isFlat`: a circle, otherwise only from left to right
Texture MakeFall(bool isFlat) {
  constexpr int kSize = 64;
  Texture out;
  out.width = out.height = kSize;
  out.format = Texture::Format::I8;
  out.pixels.resize(TextureLevelSize(out.format, kSize, kSize));
  for (int y = 0; y < kSize; ++y)
    for (int x = 0; x < kSize; ++x) {
      const auto way = [](int i) { return (static_cast<float>(i) + 0.5f) * 2 / kSize - 1; };
      const float strength = Strength(isFlat ? std::hypot(way(x), way(y)) : std::fabs(way(x)));
      // Blocks of 8 times 4
      const int block = y / 4 * (kSize / 8) + x / 8;
      const bool isEdge = x == 0 || x == kSize - 1 || (isFlat && (y == 0 || y == kSize - 1)); // it goes on outside
      out.pixels[static_cast<std::size_t>(block * 32 + y % 4 * 8 + x % 8)] = isEdge ? 0 : static_cast<std::uint8_t>(strength * 255);
    }
  return out;
}

void UseFall(const Texture& texture, int place, const Matrix& matrix) {
  UseTexture(texture, place, false);
  Mtx loaded = {};
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(matrix[row].data(), 4, loaded[row]);
  const u32 number = GX_TEXMTX0 + static_cast<u32>(place) * 3;
  GXLoadTexMtxImm(loaded, number, GX_MTX2x4);
  GXSetTexCoordGen(static_cast<GXTexCoordID>(place), GX_TG_MTX2x4, GX_TG_POS, number);
}

} // namespace

void SetShines(std::vector<Shine> shines) { g_shines = std::move(shines); }
const std::vector<Shine>& Shines() { return g_shines; }

bool ShineBall::Touches(const Vector& low, const Vector& high) const {
  float sum = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    const float away = middle[i] - std::clamp(middle[i], low[i], high[i]);
    sum += away * away;
  }
  return sum < reach * reach;
}

std::optional<ShineBall> FindShineBall(const Shine& shine, const Matrix& place) {
  const auto back = Invert(place);
  if (!back)
    return std::nullopt;
  float size = 0; // the longest way in the model for one metre
  for (const auto& row : *back)
    size = std::max(size, std::hypot(row[0], row[1], row[2]));
  return ShineBall{Transform(*back, shine.position), shine.reach * size};
}

void UseShine(const Shine& shine, const MaterialSet::Material& material, const std::vector<Film>& textures, const Matrix& place, float seconds) {
  static const Texture kRound = MakeFall(true), kUp = MakeFall(false), kWhite = WhiteTexture();
  const float scale = 0.5f / shine.reach;
  const Vector& p = shine.position;
  UseFall(kRound, 0, Multiply({{{scale, 0, 0, 0.5f - p[0] * scale}, {0, 0, scale, 0.5f - p[2] * scale}, {0, 0, 0, 1}}}, place));
  UseFall(kUp, 1, Multiply({{{0, scale, 0, 0.5f - p[1] * scale}, {0, 0, 0, 0.5f}, {0, 0, 0, 1}}}, place));

  const auto main = material.MainPicture();
  const MaterialSet::Layer* const layer = main ? &material.layers[*main] : nullptr;
  UseTexture(layer ? textures[static_cast<std::size_t>(layer->texture)].At(seconds) : kWhite, 2, true);
  Mtx matrix = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
  if (layer) {
    const auto move = layer->Move(seconds);
    matrix[0][0] = layer->scaleU;
    matrix[0][3] = layer->scaleU * move[0];
    matrix[1][1] = layer->scaleV;
    matrix[1][3] = layer->scaleV * move[1];
  }
  GXLoadTexMtxImm(matrix, GX_TEXMTX2, GX_MTX2x4);
  GXSetTexCoordGen(GX_TEXCOORD2, GX_TG_MTX2x4, layer && layer->coordinates == 1 ? GX_TG_TEX1 : GX_TG_TEX0, GX_TEXMTX2);

  // Colour * round * up * picture
  GXSetTevColor(GX_TEVREG0, GXColor{shine.color[0], shine.color[1], shine.color[2], 255});
  for (int i = 0; i < 3; ++i) {
    const auto stage = static_cast<GXTevStageID>(i);
    GXSetTevOrder(stage, static_cast<GXTexCoordID>(i), static_cast<GXTexMapID>(i), GX_COLOR_NULL);
    GXSetTevColorIn(stage, GX_CC_ZERO, i == 0 ? GX_CC_C0 : GX_CC_CPREV, GX_CC_TEXC, GX_CC_ZERO);
    GXSetTevColorOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
    GXSetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  }
  GXSetNumChans(0);
  GXSetNumTevStages(3);
  GXSetNumTexGens(3);
  GXSetCullMode(material.twoSided ? GX_CULL_NONE : GX_CULL_FRONT);
}

} // namespace vexxed
