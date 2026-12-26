// Tests of the decoder for the pictures of movies, with pictures made here.
#include "movie_builder.hpp"
#include "movies/movie_picture.hpp"

#include <algorithm>
#include <cstdio>
#include <random>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

// Red, green and blue
static std::array<int, 3> Pixel(const Texture& picture, int x, int y) {
  const std::uint8_t* const block = picture.pixels.data() + (y / 4 * (picture.width / 4) + x / 4) * 64 + (y % 4 * 4 + x % 4) * 2;
  return {block[1], block[32], block[33]};
}

static std::array<double, 3> ToColor(double y, double blue, double red) {
  return {y + 1.402 * (red - 128), y - 0.344136 * (blue - 128) - 0.714136 * (red - 128), y + 1.772 * (blue - 128)};
}

int main() {
  MoviePictureDecoder decoder;
  Texture picture;
  std::string error;
  // Both colors stay the same within 2 by 2 pixels, because the format has only one value for them.
  const auto smooth = [](int x, int y) -> std::array<double, 3> { return {60.0 + 2 * x + y, 100.0 + (x / 2 * 2), 150.0 - (y / 2 * 2)}; };
  const auto busy = [](int x, int y) -> std::array<double, 3> { return {(x * 7 + y * 13) % 5 < 2 ? 200.0 : 40.0, 128, x < 16 ? 90.0 : 170.0}; };
  for (const bool startsAnew : {false, true}) {
    for (const int length : {8, 12, 16}) { // short codes have a table, long ones do not
      for (const auto& color : {std::function<std::array<double, 3>(int, int)>(smooth), std::function<std::array<double, 3>(int, int)>(busy)}) {
        PictureOptions options;
        options.width = 48;
        options.startsAnew = startsAnew;
        options.codeLength = length;
        const Bytes data = MakePicture(options, color);
        const bool isRead = decoder.Decode(data.data(), data.size(), 48, 32, picture, error);
        CHECK(isRead);
        if (!isRead) {
          std::printf("%s\n", error.c_str());
          continue;
        }
        double worst = 0;
        for (int y = 0; y < 32; ++y)
          for (int x = 0; x < 48; ++x) {
            const auto [bright, blue, red] = color(x, y);
            const auto wanted = ToColor(bright, blue, red);
            const auto found = Pixel(picture, x, y);
            for (std::size_t i = 0; i < 3; ++i)
              worst = std::max(worst, std::abs(std::clamp(wanted[i], 0.0, 255.0) - found[i]));
          }
        CHECK(worst < 4); // the numbers are rounded when the picture is made
      }
    }
  }

  // White, black and gray are exact.
  for (const int level : {0, 128, 255}) {
    const Bytes data = MakePicture({}, [&](int, int) -> std::array<double, 3> { return {static_cast<double>(level), 128, 128}; });
    CHECK(decoder.Decode(data.data(), data.size(), 32, 32, picture, error));
    CHECK((Pixel(picture, 31, 31) == std::array<int, 3>{level, level, level}));
  }
  CHECK(picture.width == 32 && picture.height == 32 && picture.pixels.size() == 32 * 32 * 4 && picture.pixels[0] == 255);

  const Bytes good = MakePicture({}, smooth);
  CHECK(decoder.Decode(good.data(), good.size(), 32, 32, picture, error));
  CHECK(!decoder.Decode(good.data(), good.size(), 48, 32, picture, error)); // another size
  CHECK(!decoder.Decode(good.data(), good.size(), 30, 32, picture, error));
  // Cut off anywhere. The memory has exactly the size of the data, so that a test with a memory checker finds each mistake.
  for (std::size_t size = 0; size < good.size(); ++size) {
    const Bytes cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size));
    CHECK(!decoder.Decode(cut.data(), cut.size(), 32, 32, picture, error));
  }
  // Damaged data must not crash; it may look like a picture by chance.
  std::mt19937 random(1);
  for (int i = 0; i < 3000; ++i) {
    Bytes damaged = good;
    for (int k = 0; k < 3; ++k)
      damaged[random() % damaged.size()] = static_cast<std::uint8_t>(random());
    decoder.Decode(damaged.data(), damaged.size(), 32, 32, picture, error);
  }

  std::printf("%s\n", failures == 0 ? "All tests passed" : "Tests failed");
  return failures == 0 ? 0 : 1;
}
