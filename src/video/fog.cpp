#include "fog.hpp"

#include <dolphin/gx.h>

#include <array>

namespace vexxed {
namespace {
LevelFog g_fog;
}

void SetFog(const LevelFog& fog) {
  g_fog = fog;
  UseFog(FogUse::None);
}

void UseFog(FogUse use) {
  const auto range = g_fog.ForChip();
  if (use == FogUse::None || !g_fog.IsOn() || range.start == range.end) {
    GXSetFog(GX_FOG_NONE, 0, 1, 0.1f, 1, GXColor{0, 0, 0, 0});
    return;
  }
  // The chip knows only the depth in the picture. How far that is depends on the projection.
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const float farthest = projection[6] / projection[5];
  const float nearest = projection[6] / (projection[5] - 1);
  const auto color = use == FogUse::Black ? std::array<std::uint8_t, 3>{} : g_fog.Bytes();
  GXSetFog(GX_FOG_PERSP_LIN, range.start, range.end, nearest, farthest, GXColor{color[0], color[1], color[2], 255});
}

} // namespace vexxed
