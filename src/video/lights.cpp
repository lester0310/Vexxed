#include "lights.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace vexxed {
namespace {

LevelLights lights;
Matrix toCamera = kNoChange;

} // namespace

void SetLights(LevelLights others, const Mtx camera) {
  lights = std::move(others);
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(camera[row], 4, toCamera[row].begin());
}

void SetLamp() {
  LevelLight light;
  light.kind = LevelLight::Kind::Sun;
  light.color = {1, 1, 1};
  light.strength = 0.7f;
  LevelTuning bright; // because nothing makes this picture brighter later
  bright.object = 1.5f;
  bright.world = 1.2f;
  LevelLights lamp(bright);
  lamp.Add(light, {-5, 8, 10}, 1);
  constexpr Mtx kCamera = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
  SetLights(std::move(lamp), kCamera);
}

float LeastLight() { return lights.Tuning().leastLight; }

LevelLights::Chosen ChooseLights(LitKind kind, const Matrix& place) {
  return lights.Choose(kind, {place[0][3], place[1][3], place[2][3]});
}

void UseLights(LitKind kind, const LevelLights::Chosen& chosen, const CharacterGlow* glow) {
  GXSetNumChans(1);
  const GXColorSrc source = kind == LitKind::Character ? GX_SRC_REG : GX_SRC_VTX; // characters have no colours of their own
  GXSetChanMatColor(GX_COLOR0A0, GXColor{255, 255, 255, 255});
  GXSetChanCtrl(GX_ALPHA0, GX_FALSE, GX_SRC_REG, source, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  if (kind == LitKind::None) {
    GXSetChanCtrl(GX_COLOR0, GX_FALSE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
    return;
  }
  const float part = glow != nullptr ? glow->levelLight : 1;
  const auto less = [part](std::uint8_t color) { return static_cast<u8>(static_cast<float>(color) * part); };
  const auto ambient = lights.Ambient(kind);
  GXSetChanAmbColor(GX_COLOR0A0, GXColor{less(ambient[0]), less(ambient[1]), less(ambient[2]), 255});
  u32 mask = 0;
  for (std::size_t i = 0; i < chosen.count; ++i) {
    const LevelLights::ForChip light = lights.Get(kind, chosen.numbers[i]);
    const Vector position = Transform(toCamera, light.position);
    GXLightObj object;
    GXInitLightPos(&object, position[0], position[1], position[2]);
    GXInitLightDir(&object, 0, -1, 0);
    GXInitLightAttn(&object, 1, 0, 0, light.constant, light.linear, 0);
    GXInitLightColor(&object, GXColor{less(light.color[0]), less(light.color[1]), less(light.color[2]), 255});
    const auto number = static_cast<GXLightID>(GX_LIGHT0 << i);
    GXLoadLightObjImm(&object, number);
    mask |= number;
  }
  if (glow != nullptr) {
    static_assert(LevelLights::kMost + CharacterGlow::kMost <= 8, "the chip has no more");
    for (std::size_t i = 0; i < glow->count; ++i) {
      const auto& [place, color, fade] = glow->lights[i];
      const Vector position = Transform(toCamera, place);
      GXLightObj object;
      GXInitLightPos(&object, position[0], position[1], position[2]);
      GXInitLightDir(&object, 0, -1, 0);
      GXInitLightAttn(&object, 1, 0, 0, 1, 0, fade);
      GXInitLightColor(&object, GXColor{color[0], color[1], color[2], 255});
      const auto number = static_cast<GXLightID>(GX_LIGHT0 << (LevelLights::kMost + i));
      GXLoadLightObjImm(&object, number);
      mask |= number;
    }
    GXSetChanMatColor(GX_COLOR0A0, GXColor{glow->tint[0], glow->tint[1], glow->tint[2], 255});
  }
  // Without lights, the original also changes the diffuse function. That makes no difference, but Aurora would have to
  // prepare the materials again.
  GXSetChanCtrl(GX_COLOR0, GX_TRUE, GX_SRC_REG, source, mask, GX_DF_CLAMP, GX_AF_SPOT);
}

void LoadPlace(const Matrix& view, unsigned int number) {
  Mtx place, turn;
  std::array<float, 3> sizes{};
  for (std::size_t i = 0; i < 3; ++i)
    sizes[i] = std::sqrt(view[0][i] * view[0][i] + view[1][i] * view[1][i] + view[2][i] * view[2][i]);
  for (std::size_t row = 0; row < 3; ++row) {
    std::copy_n(view[row].data(), 4, place[row]);
    // Divided twice: the directions on something flat turn the other way.
    for (std::size_t i = 0; i < 3; ++i)
      turn[row][i] = sizes[i] > 0 ? view[row][i] / (sizes[i] * sizes[i]) : 0;
    turn[row][3] = 0;
  }
  GXLoadPosMtxImm(place, GX_PNMTX0 + number * 3);
  GXLoadNrmMtxImm(turn, GX_PNMTX0 + number * 3);
}

} // namespace vexxed
