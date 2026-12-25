// Tests of the font reader with a font made here, so that no game file is needed.
#include "files/font.hpp"

#include <bit>
#include <cstdio>

using vexxed::Font;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Put(Bytes& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out.push_back(static_cast<std::uint8_t>(value >> shift));
}
static void Put(Bytes& out, float value) { Put(out, std::bit_cast<std::uint32_t>(value)); }

// Every letter is 10 wide and 20 high, the space is 5 wide.
static Bytes Make(std::uint32_t letters, float width = 10) {
  const std::string texture = std::string("Y:\\Data\\Textures\\Test_nm.tga") + '\0';
  Bytes out{'S', 'W', 'A', 'P'};
  Put(out, 3u);
  std::uint32_t offset = 8 + 3 * 24;
  const auto part = [&](const char (&name)[5], std::uint32_t size) {
    for (int i = 0; i < 4; ++i)
      out.push_back(static_cast<std::uint8_t>(name[i]));
    for (int i = 0; i < 3; ++i)
      Put(out, 0xFFFFFFFFu);
    Put(out, offset);
    Put(out, size);
    offset += size;
  };
  part("WDHT", letters * 8);
  part("UV\0\0", letters * 16);
  part("Txtr", static_cast<std::uint32_t>(texture.size()));
  for (std::uint32_t i = 0; i < letters; ++i) {
    Put(out, i == ' ' ? 5.0f : width);
    Put(out, 20.0f);
  }
  for (std::uint32_t i = 0; i < letters; ++i) {
    Put(out, static_cast<float>(i));
    Put(out, 0.25f);
    Put(out, 0.5f);
    Put(out, 0.75f);
  }
  out.insert(out.end(), texture.begin(), texture.end());
  return out;
}

int main() {
  std::string error;
  const Bytes good = Make(176);
  const auto font = Font::Parse(good, error);
  CHECK(font.has_value());
  if (font) {
    CHECK(font->letters.size() == 176 && font->textureName == "data\\textures\\test_nm.tgax");
    CHECK(font->Get('A').left == 65 && font->Get('A').bottom == 0.75f && font->LineHeight() == 20);
    CHECK(font->Get('\xAF').left == 175);
    CHECK(font->Get('\xB0').left == '?'); // the first letter that is missing
    CHECK(font->Get('\xFF').left == '?');
    CHECK(font->Width("ab c") == 35 && font->Width("ab\nabc\na") == 30 && font->Width("") == 0);
    CHECK(font->Wrap("aa bb cc", 45) == "aa bb\ncc");
    CHECK(font->Wrap("aa bb cc", 44) == "aa\nbb\ncc");
    CHECK(font->Wrap("aa\nbb cc", 45) == "aa\nbb cc");
    CHECK(font->Wrap("abcdefgh i", 45) == "abcdefgh\ni"); // a word that is too long stays whole
    CHECK(font->Wrap("", 45).empty());
  }

  CHECK(!Font::Parse({}, error));
  CHECK(!Font::Parse(Make(64), error));
  CHECK(!Font::Parse(Make(176, -1), error));
  Bytes cut = good;
  cut.resize(cut.size() - 1);
  CHECK(!Font::Parse(cut, error));
  Bytes parts = good;
  parts[4] = 0xFF;
  CHECK(!Font::Parse(parts, error));
  Bytes name = good;
  name[0] = 'X';
  CHECK(!Font::Parse(name, error));

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
