#include "particles/hot_air.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// 4 by 4 pixels of one color
static Texture Plain(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t opacity) {
  Texture out{Texture::Format::RGBA8, 4, 4, 1, std::vector<std::uint8_t>(64)};
  for (std::size_t i = 0; i < 16; ++i) {
    out.pixels[2 * i] = opacity;
    out.pixels[2 * i + 1] = red;
    out.pixels[32 + 2 * i] = green;
    out.pixels[32 + 2 * i + 1] = blue;
  }
  return out;
}

static void TestPictures() {
  const auto color = ReadablePicture(Plain(10, 20, 30, 40)).At(0.5f, 0.5f);
  CHECK(Near(color[0], 10) && Near(color[1], 20) && Near(color[2], 30) && Near(color[3], 40));
  // Red and blue, one pixel each in the first row; the rest is red
  Texture packed{Texture::Format::CMPR, 8, 8, 1, std::vector<std::uint8_t>(32)};
  packed.pixels[0] = 0xF8;
  packed.pixels[3] = 0x1F;
  packed.pixels[4] = 0x10; // 0, 1, 0, 0
  const ReadablePicture picture(packed);
  CHECK(Near(picture.At(0.5f / 8, 0.5f / 8)[0], 255) && Near(picture.At(1.5f / 8, 0.5f / 8)[2], 255) && Near(picture.At(1.5f / 8, 0.5f / 8)[0], 0));
  CHECK(Near(picture.At(1.0f / 8, 0.5f / 8)[0], 127.5f));
}

static void TestGrids() {
  const HotAir::Projection projection = {1, 0, 4.0f / 3, 0, -0.01f, -1.01f};
  const Matrix view = kNoChange;
  ParticleWorld::Quad quad{};
  quad.corners = {{{-1, -1, -10}, {1, -1, -10}, {1, 1, -10}, {-1, 1, -10}}};
  quad.color = {255, 255, 255, 255};
  quad.right = quad.bottom = 1;
  quad.blend = Particle::Blend::Normal;
  constexpr std::size_t kMiddle = HotAir::Grid().size() / 2;
  const auto middle = [&](const Texture& texture, std::vector<ParticleWorld::Quad> quads) {
    const ReadablePicture picture(texture);
    const std::vector<const ReadablePicture*> pictures(quads.size(), &picture);
    const auto grids = HotAir::Bend(quads, pictures, view, projection);
    CHECK(grids.size() == 1 || grids.size() == 2);
    return grids.at(0).at(kMiddle);
  };
  const auto still = middle(Plain(128, 128, 0, 255), {quad});
  CHECK(Near(still.x, 0) && Near(still.y, 0) && Near(still.right, 0.5f) && Near(still.down, 0.5f) && still.depth < 0 && still.depth > -1);
  const auto moved = middle(Plain(228, 28, 0, 255), {quad}); // ten pixels to the right and up
  CHECK(Near(moved.right, 0.5f + 10 / 640.0f) && Near(moved.down, 0.5f - 10 / 448.0f));
  CHECK(Near(middle(Plain(228, 28, 0, 0), {quad}).right, 0.5f)); // it cannot be seen
  // Two over each other: the second covers half of the first
  auto half = quad;
  half.color[3] = 0;
  CHECK(Near(middle(Plain(228, 28, 0, 255), {quad, half}).right, 0.5f + 10 / 640.0f));
  CHECK(Near(middle(Plain(228, 28, 0, 255), {half, quad}).right, 0.5f + 10 / 640.0f));
  // Behind the camera
  for (auto& corner : quad.corners)
    corner[2] = 10;
  const ReadablePicture picture(Plain(0, 0, 0, 0));
  const ReadablePicture* const one = &picture;
  CHECK(HotAir::Bend({&quad, 1}, {&one, 1}, view, projection).empty());
}

int main() {
  TestPictures();
  TestGrids();
  std::puts(failures == 0 ? "All tests passed" : "Some tests failed");
  return failures == 0 ? 0 : 1;
}
