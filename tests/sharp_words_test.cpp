// Tests of the words that become sharp. The pictures are drawn here: rings of different sizes, not files of the game.
#include "menu/sharp_words.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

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

static void TestIsWord() {
  const Texture picture = Ring(20, 2);
  CHECK(SharpWords::IsWord("data\\textures\\frontend\\spanish\\opt_newgame-dark.tga", picture));
  CHECK(SharpWords::IsWord("data\\textures\\frontend\\opt_empty-greyedout.tga", picture));
  CHECK(!SharpWords::IsWord("data\\textures\\frontend\\w3-icon.tga", picture));
  CHECK(!SharpWords::IsWord("data\\textures\\sky\\opt_newgame-dark.tga", picture));
}

// Gives rings of four sizes as the pictures "game1" to "game4".
struct Rings {
  int reads = 0;
  std::optional<Texture> operator()(const std::string& name) {
    ++reads;
    const auto digit = name.find("game");
    return digit != std::string::npos && name[digit + 4] >= '1' && name[digit + 4] <= '4' ? std::optional(Ring(static_cast<float>(16 + 3 * (name[digit + 4] - '0')), 1)) : std::nullopt;
  }
};

static void TestSmall() {
  Rings rings;
  const SharpWords::Read read = [&](const std::string& name) { return rings(name); };
  SharpWords words;
  const std::string name = "data\\textures\\frontend\\spanish\\options-dark.tga";
  const Texture made = words.Sharpen(name, Ring(23.5f, 2), read); // not one of the examples
  CHECK(made.width == 1024 && made.height == 256 && made.levels == 3);
  const Texture large = words.Sharpen("data\\textures\\frontend\\options-dark.tga", Ring(23.5f, 1), read); // the same from a large picture
  CHECK(large.width == 1024 && large.height == 256);
  if (made.width == 1024 && large.width == 1024)
    CHECK(Difference(made, large) < 2);
  const int before = rings.reads;
  CHECK(words.Sharpen(name, Ring(22, 2), read).pixels == made.pixels);
  CHECK(rings.reads == before); // it remembers
}

// A black bar in a blue glow gets an edge without steps, but not a soft one.
static void TestEdges() {
  Texture bar = Ring(1, 1);
  for (int y = 0; y < bar.height; ++y)
    for (int x = 0; x < bar.width; ++x) {
      std::uint8_t* const p = bar.pixels.data() + PlaceOf(x, y, bar.width);
      const bool isInside = x >= 100 && x < 108;
      p[0] = 255, p[1] = 0, p[32] = 0, p[33] = isInside ? 0 : 255;
    }
  SharpWords words;
  const SharpWords::Read none = [](const std::string&) { return std::optional<Texture>(); };
  const Texture made = words.Sharpen("data\\textures\\frontend\\options-dark.tga", bar, none);
  CHECK(made.width == 1024);
  if (made.width != 1024)
    return;
  const auto blue = [&](int x) { return made.pixels[PlaceOf(x, 128, 1024) + 33]; };
  CHECK(blue(397) > 250 && blue(402) < 5 && blue(429) < 5 && blue(434) > 250);
  // Without its dark picture, a light one stays as it is.
  CHECK(words.Sharpen("data\\textures\\frontend\\options-light.tga", bar, none).pixels == bar.pixels);
}

// The gray glow is darker than the blue one, and darkest at its edge. All of it stays.
static void TestGray() {
  Texture bar = Ring(1, 1);
  for (int y = 0; y < bar.height; ++y)
    for (int x = 0; x < bar.width; ++x) {
      std::uint8_t* const p = bar.pixels.data() + PlaceOf(x, y, bar.width);
      const int away = std::max({100 - x, x - 107, 0}); // from the letter
      const float alpha = std::clamp(1 - static_cast<float>(away) / 20, 0.0f, 1.0f);
      p[0] = static_cast<std::uint8_t>(255 * alpha);
      p[1] = p[32] = p[33] = static_cast<std::uint8_t>(away == 0 ? 0 : 255 * (0.54f + 0.36f * alpha * alpha));
    }
  SharpWords words;
  const Texture made = words.Sharpen("data\\textures\\frontend\\opt_empty-greyedout.tga", bar, [](const std::string&) { return std::optional<Texture>(); });
  CHECK(made.width == 1024);
  if (made.width != 1024)
    return;
  for (const int x : {84, 88, 92, 96, 111, 115, 119, 123}) {
    const std::uint8_t *const from = bar.pixels.data() + PlaceOf(x, 32, 256), *const to = made.pixels.data() + PlaceOf(4 * x + 2, 128, 1024);
    CHECK(std::abs(from[0] - to[0]) < 12 && std::abs(from[1] - to[1]) < 12);
  }
  const std::uint8_t* const letter = made.pixels.data() + PlaceOf(4 * 104, 128, 1024);
  CHECK(letter[0] > 250 && letter[1] < 5);
}

static void TestLetters() {
  // The left half of each block is a letter, the right one is empty.
  Texture font;
  font.format = Texture::Format::I4;
  font.width = font.height = 64;
  for (std::size_t i = 0; i < TextureLevelSize(font.format, 64, 64); ++i)
    font.pixels.push_back(i % 4 < 2 ? 0xFF : 0);
  const Texture made = SharpWords::SharpenLetters(font);
  CHECK(made.format == Texture::Format::I8 && made.width == 256 && made.height == 256 && made.levels == 3);
  CHECK(made.pixels.size() == TextureLevelSize(made.format, 256, 256) + TextureLevelSize(made.format, 128, 128) + TextureLevelSize(made.format, 64, 64));
  const auto at = [&](int x) { return made.pixels[static_cast<std::size_t>(x / 8 * 32 + x % 8)]; };
  CHECK(at(13) == 255 && at(18) == 0 && at(29) == 0 && at(34) == 255);
  CHECK(SharpWords::SharpenLetters(made).pixels == made.pixels); // not such a picture
}

// A word that was kept looks the same at the next start, without the English pictures. A damaged file, or one of another picture, does
// not count.
static void TestKept() {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("vexxed_words_" + std::to_string(std::random_device()()));
  const std::string name = "data\\textures\\frontend\\spanish\\options-dark.tga";
  Rings rings;
  const SharpWords::Read read = [&](const std::string& from) { return rings(from); };
  const auto make = [&](const Texture& small, bool keeps) {
    rings.reads = 0;
    SharpWords words;
    if (keeps)
      words.KeepIn(folder);
    return words.Sharpen(name, small, read);
  };
  const Texture small = Ring(23.5f, 2), usual = make(small, false);
  CHECK(!std::filesystem::exists(folder));
  CHECK(make(small, true).pixels == usual.pixels && rings.reads > 0);
  CHECK(make(small, true).pixels == usual.pixels && rings.reads == 0);

  const Texture other = Ring(20, 2);
  CHECK(make(other, true).pixels == make(other, false).pixels);
  CHECK(make(small, true).pixels == usual.pixels && rings.reads > 0); // the other one had taken its place

  const std::filesystem::path file = folder / "spanish_options-dark.tga.word";
  CHECK(std::filesystem::exists(file));
  {
    std::fstream damaged(file, std::ios::binary | std::ios::in | std::ios::out);
    damaged.seekp(5000);
    damaged.put(77);
  }
  CHECK(make(small, true).pixels == usual.pixels && rings.reads > 0);
  std::filesystem::resize_file(file, 100);
  CHECK(make(small, true).pixels == usual.pixels && rings.reads > 0);
  CHECK(make(small, true).pixels == usual.pixels && rings.reads == 0); // repaired
  std::error_code error;
  std::filesystem::remove_all(folder, error);
}

// The menu first asks for a word of the port, without a picture. If the port keeps that of the disc, it must still get it then.
static void TestDiscWord() {
  const std::string name = "data\\textures\\frontend\\spanish\\opt_rumble-dark.tga";
  const Texture disc = Ring(12, 4);
  const auto read = [&](const std::string& from) { return from.find("spanish") != std::string::npos ? std::optional(disc) : std::nullopt; };
  SharpWords words;
  CHECK(words.Sharpen(name, {}, read).width == 0);
  CHECK(words.Sharpen(name, disc, read).width != 0);
  // "Retry" can be set from these letters in one of its two pictures only, so both stay as on the disc.
  const std::string retry = "data\\textures\\frontend\\spanish\\opt_retry";
  for (const char* const missing : {"-dark", "-light", ""}) {
    const auto letters = [&](const std::string& from) {
      Texture all;
      all.width = 512, all.height = 64;
      all.pixels.assign(TextureLevelSize(all.format, all.width, all.height), 200);
      return *missing != 0 && from.find(missing) != std::string::npos ? std::nullopt : std::optional(all);
    };
    SharpWords others;
    for (const char* const kind : {"-dark.tga", "-light.tga"})
      CHECK((others.Sharpen(retry + kind, {}, letters).width != 0) == (*missing == 0));
  }
}

int main() {
  TestDiscWord();
  TestKept();
  TestLetters();
  TestIsWord();
  TestSmall();
  TestEdges();
  TestGray();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
