#include "live_picture.hpp"

#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vexxed {

namespace {
constexpr std::uint16_t kWidth = 1024, kHeight = 512;
}

Film MakeLivePicture() {
  // Aurora finds the finished picture by the address of these pixels. Until then they are black.
  Film film;
  film.pictures.push_back({Texture::Format::RGBA8, kWidth, kHeight, 1, std::vector<std::uint8_t>(TextureLevelSize(Texture::Format::RGBA8, kWidth, kHeight))});
  film.pictures.back().isRewritten = true;
  return film;
}

void BeginLivePicture(const Matrix& camera, float degreesWide, float degreesHigh, Mtx view) {
  // The camera can be hundreds of metres away and see only a few degrees, so what is close to it does not matter.
  constexpr float kNearest = 5, kFarthest = 2000, kRadians = 3.14159265f / 180;
  GXCreateFrameBuffer(kWidth, kHeight);
  GXSetViewport(0, 0, kWidth, kHeight, 0, 1);
  GXSetScissor(0, 0, kWidth, kHeight);
  Mtx44 projection;
  C_MTXPerspective(projection, degreesHigh, std::tan(degreesWide / 2 * kRadians) / std::tan(degreesHigh / 2 * kRadians), kNearest, kFarthest);
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(camera[row].data(), 4, view[row]);
  GXSetProjection(projection, GX_PERSPECTIVE);
  GXLoadPosMtxImm(view, GX_PNMTX0);
  GXLoadNrmMtxImm(view, GX_PNMTX0);
}

void EndLivePicture(const std::vector<Film>& textures) {
  GXSetTexCopySrc(0, 0, kWidth, kHeight);
  GXSetTexCopyDst(kWidth, kHeight, GX_TF_RGBA8, GX_FALSE);
  for (const Film& film : textures)
    GXCopyTex(const_cast<std::uint8_t*>(film.pictures[0].pixels.data()), GX_FALSE);
  GXRestoreFrameBuffer();
}

} // namespace vexxed
