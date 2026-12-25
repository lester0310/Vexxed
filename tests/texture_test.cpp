// Tests of the texture reader with textures made here, so that no game file is needed.
#include "files/texture.hpp"

#include <cstdio>

using vexxed::Texture;
using vexxed::TextureLevelSize;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Put(Bytes& bytes, std::size_t at, std::uint32_t value, int size) {
  for (int i = 0; i < size; ++i)
    bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * (size - 1 - i)));
}

static Bytes Make(int format, std::uint32_t width, std::uint32_t height, std::uint32_t levels, std::size_t pixels) {
  Bytes file(32 + pixels, 0xAB);
  for (int i = 0; i < 32; ++i)
    file[i] = 0;
  Put(file, 0x08, static_cast<std::uint32_t>(pixels), 4);
  Put(file, 0x10, width, 2);
  Put(file, 0x12, height, 2);
  file[0x1D] = static_cast<std::uint8_t>(format);
  file[0x1F] = static_cast<std::uint8_t>(levels);
  return file;
}

int main() {
  std::string error;
  CHECK(TextureLevelSize(Texture::Format::RGBA8, 64, 64) == 16384);
  CHECK(TextureLevelSize(Texture::Format::CMPR, 64, 64) == 2048);
  CHECK(TextureLevelSize(Texture::Format::I4, 16, 16) == 128);
  CHECK(TextureLevelSize(Texture::Format::I8, 32, 32) == 1024);
  CHECK(TextureLevelSize(Texture::Format::CMPR, 1, 1) == 32); // a whole block

  const auto plain = Texture::Parse(Make(44, 8, 4, 0, 128), error);
  CHECK(plain && plain->format == Texture::Format::RGBA8 && plain->width == 8 && plain->height == 4);
  CHECK(plain && plain->levels == 1 && plain->pixels.size() == 128);

  // Two levels: 32 bytes for the table, then 16x16 (128 bytes) and 8x8 (32 bytes).
  Bytes file = Make(48, 16, 16, 2, 32 + 128 + 32);
  Put(file, 32, 32, 4);
  Put(file, 36, 16, 2);
  Put(file, 38, 16, 2);
  Put(file, 40, 160, 4);
  Put(file, 44, 8, 2);
  Put(file, 46, 8, 2);
  const auto levels = Texture::Parse(file, error);
  CHECK(levels && levels->format == Texture::Format::CMPR && levels->levels == 2 && levels->pixels.size() == 160);
  CHECK(levels && levels->pixels[0] == 0xAB); // the table is not part of the pixels

  Bytes gap = file;
  Put(gap, 40, 192, 4);
  CHECK(!Texture::Parse(gap, error));
  Bytes negative = file;
  Put(negative, 32, 0xFFFFFFE0u, 4);
  CHECK(!Texture::Parse(negative, error));

  CHECK(!Texture::Parse({}, error));
  CHECK(!Texture::Parse(Make(99, 8, 4, 0, 128), error)); // unknown format
  CHECK(!Texture::Parse(Make(44, 8, 8, 0, 128), error)); // not enough pixels
  CHECK(!Texture::Parse(Make(44, 0, 4, 0, 128), error));
  CHECK(!Texture::Parse(Make(44, 4096, 4, 0, 128), error));
  CHECK(!Texture::Parse(Make(48, 8, 8, 200, 32), error));
  Bytes cut = Make(44, 8, 4, 0, 128);
  cut.pop_back();
  CHECK(!Texture::Parse(cut, error));
  Bytes palette = Make(44, 8, 4, 0, 128);
  Put(palette, 0x0C, 32, 4);
  CHECK(!Texture::Parse(palette, error));

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
