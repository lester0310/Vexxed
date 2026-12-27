// Particles that bend the picture behind them: hot air, drops, and the rings and waves around Vexx in the water.
//
// The original draws them on a gray picture. Then red moves what is behind to the side and green moves it up or down, gray (128) leaves it
// where it is: CShimmerEffectPS2::PostRender of Vexx Decompiled, with an indirect texture. Aurora has none, so here each of them is a small
// grid that shows a copy of the finished picture, and each corner of the grid takes another place of it.
#pragma once

#include "files/matrix.hpp"
#include "files/texture.hpp"
#include "particles/particle_world.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace vexxed {

// The colors of a texture where the processor can read them.
class ReadablePicture {
public:
  explicit ReadablePicture(const Texture& texture); // its largest size
  // Red, green, blue and opacity from 0 to 255, mixed from the four closest pixels. The place goes from 0 to 1.
  std::array<float, 4> At(float right, float down) const;

private:
  int m_width, m_height;
  std::vector<std::array<std::uint8_t, 4>> m_pixels;
};

class HotAir {
public:
  // As from GXGetProjectionv, without the kind. Only for a camera that sees far things smaller.
  using Projection = std::array<float, 6>;
  static constexpr std::size_t kCells = 16; // in each direction, of a particle

  struct Corner {
    float x, y, depth;  // on the screen: from -1 to 1, up; the depth from -1 to 0
    float right, down;  // what it shows of the picture, from 0 to 1
  };
  using Grid = std::array<Corner, (kCells + 1) * (kCells + 1)>;

  // `pictures`: those of the quads, by their number. A quad that reaches behind the camera has no grid.
  static std::vector<Grid> Bend(std::span<const ParticleWorld::Quad> quads, std::span<const ReadablePicture* const> pictures, const Matrix& view,
                                const Projection& projection);
};

} // namespace vexxed
