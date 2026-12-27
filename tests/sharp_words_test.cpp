// Tests of the words that become sharp. The pictures are drawn here: rings of different sizes, not files of the game.
#include "menu/sharp_words.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static std::size_t PlaceOf(int x, int y, int width) { return static_cast<std::size_t>((y / 4 * (width / 4) + x / 4) * 64 + (y % 4 * 4 + x % 4) * 2); }

// A white ring with a hard edge. `scale`: 1 large, 2 the same but halved
static Texture Ring(float radius, int scale) {
  Texture out;
  out.width = static_cast<std::uint16_t>(256 / scale);
  out.height = static_cast<std::uint16_t>(64 / scale);
  out.pixels.resize(TextureLevelSize(out.format, out.width, out.height));
  for (int y = 0; y < out.height; ++y)
    for (int x = 0; x < out.width; ++x) {
      int inside = 0;
      for (int i = 0; i < scale * scale; ++i) {
        const float distance = std::hypot(static_cast<float>(x * scale + i % scale) - 127.5f, static_cast<float>(y * scale + i / scale) - 31.5f);
        inside += distance < radius && distance > radius - 5;
      }
      std::uint8_t* const p = out.pixels.data() + PlaceOf(x, y, out.width);
      p[0] = static_cast<std::uint8_t>(255 * inside / (scale * scale));
      p[1] = p[32] = p[33] = 255;
    }
  return out;
}

static double Difference(const Texture& a, const Texture& b) {
  double sum = 0;
  for (int y = 0; y < a.height; ++y)
    for (int x = 0; x < a.width; ++x)
      sum += std::abs(a.pixels[PlaceOf(x, y, a.width)] - b.pixels[PlaceOf(x, y, b.width)]);
  return sum / (a.width * a.height);
}

static void TestIsSmall() {
  const Texture small = Ring(20, 2), large = Ring(20, 1);
  CHECK(SharpWords::IsSmall("data\\textures\\frontend\\spanish\\opt_newgame-dark.tga", small));
  CHECK(SharpWords::IsSmall("data\\textures\\frontend\\opt_continue-dark.tga", small));
  CHECK(!SharpWords::IsSmall("data\\textures\\frontend\\opt_newgame-dark.tga", large));
  CHECK(!SharpWords::IsSmall("data\\textures\\frontend\\w3-icon.tga", small));
  CHECK(!SharpWords::IsSmall("data\\textures\\sky\\opt_newgame-dark.tga", small));
}

static void TestEnlarge() {
  int reads = 0;
  const auto read = [&](const std::string& name) -> std::optional<Texture> {
    ++reads;
    const auto digit = name.find("game");
    return digit != std::string::npos && name[digit + 4] >= '1' && name[digit + 4] <= '4' ? std::optional(Ring(static_cast<float>(16 + 3 * (name[digit + 4] - '0')), 1)) : std::nullopt;
  };
  SharpWords words;
  const std::string name = "data\\textures\\frontend\\spanish\\options-dark.tga";
  const Texture made = words.Enlarge(name, Ring(22, 2), read); // one that was among the examples
  CHECK(made.width == 256 && made.height == 64);
  if (made.width != 256)
    return;
  CHECK(Difference(made, Ring(22, 1)) < 0.3);
  const Texture other = words.Enlarge("data\\textures\\frontend\\spanish\\opt_volume-dark.tga", Ring(23.5f, 2), read); // and one that was not
  CHECK(Difference(other, Ring(23.5f, 1)) < 2);
  const int before = reads;
  CHECK(words.Enlarge(name, Ring(22, 2), read).pixels == made.pixels);
  CHECK(reads == before); // the examples are read only once
}

static void TestWithoutExamples() {
  SharpWords words;
  const Texture small = Ring(22, 2);
  CHECK(words.Enlarge("data\\textures\\frontend\\spanish\\options-dark.tga", small, [](const std::string&) { return std::optional<Texture>(); }).pixels == small.pixels);
}

int main() {
  TestIsSmall();
  TestEnlarge();
  TestWithoutExamples();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
