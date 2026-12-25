#include "font.hpp"

#include "tree_archive.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace vexxed {
namespace {

constexpr std::size_t kPartSize = 24;
constexpr std::size_t kFewestLetters = 128; // '?' and 'A' must exist

std::uint32_t Big32(const std::uint8_t* p) {
  return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}
float BigFloat(const std::uint8_t* p) { return std::bit_cast<float>(Big32(p)); }

struct Part {
  const std::uint8_t* data = nullptr;
  std::size_t size = 0;
};

} // namespace

std::optional<Font> Font::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto nameIs = [](const std::uint8_t* p, std::string_view name) {
    for (std::size_t i = 0; i < 4; ++i) {
      if (p[i] != (i < name.size() ? static_cast<std::uint8_t>(name[i]) : 0))
        return false;
    }
    return true;
  };
  if (file.size() < 8 || !nameIs(file.data(), "SWAP"))
    return fail("this is not a font");
  const std::size_t count = Big32(file.data() + 4);
  if (count > (file.size() - 8) / kPartSize)
    return fail("the font is cut off");

  Part sizes, places, texture;
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint8_t* entry = file.data() + 8 + i * kPartSize;
    Part* part = nameIs(entry, "WDHT") ? &sizes : nameIs(entry, "UV") ? &places : nameIs(entry, "Txtr") ? &texture : nullptr;
    if (part == nullptr)
      continue;
    const std::size_t offset = Big32(entry + 16);
    const std::size_t size = Big32(entry + 20);
    if (offset > file.size() || size > file.size() - offset)
      return fail("the font is cut off");
    *part = {file.data() + offset, size};
  }
  const std::size_t letterCount = sizes.size / 8;
  if (letterCount < kFewestLetters || sizes.size % 8 != 0 || places.size != letterCount * 16)
    return fail("the font has an unexpected number of letters");

  Font font;
  font.letters.reserve(letterCount);
  for (std::size_t i = 0; i < letterCount; ++i) {
    const std::uint8_t* s = sizes.data + i * 8;
    const std::uint8_t* p = places.data + i * 16;
    const Letter letter{BigFloat(s), BigFloat(s + 4), BigFloat(p), BigFloat(p + 4), BigFloat(p + 8), BigFloat(p + 12)};
    if (!std::isfinite(letter.width) || !std::isfinite(letter.height) || letter.width < 0 || letter.height < 0)
      return fail("the font has a letter with an impossible size");
    font.letters.push_back(letter);
  }

  // The name is like Y:\data\textures\...\name.tga; the disc has data\textures\...\name.tgax
  std::string name(texture.data, texture.data + texture.size);
  name = CleanFileName(name.substr(0, name.find('\0')));
  const std::size_t start = name.find("data\\");
  if (start == std::string::npos || !name.ends_with(".tga"))
    return fail("the font does not name its texture");
  font.textureName = name.substr(start) + "x";
  return font;
}

const Font::Letter& Font::Get(char letter) const {
  const auto index = static_cast<unsigned char>(letter);
  return letters[index < letters.size() ? index : '?'];
}

float Font::Width(std::string_view text) const {
  float widest = 0;
  float line = 0;
  for (const char letter : text) {
    line = letter == '\n' ? 0 : line + Get(letter).width;
    widest = std::max(widest, line);
  }
  return widest;
}

std::string Font::Wrap(std::string_view text, float width) const {
  std::string result;
  float line = 0;
  for (std::size_t i = 0; i < text.size();) {
    if (text[i] == '\n' || text[i] == ' ') {
      line = text[i] == '\n' ? 0 : line + Get(' ').width;
      result += text[i++];
      continue;
    }
    const std::size_t end = std::min(text.find_first_of(" \n", i), text.size());
    const std::string_view word = text.substr(i, end - i);
    const float wordWidth = Width(word);
    if (line + wordWidth > width && !result.empty() && result.back() == ' ') {
      result.back() = '\n';
      line = 0;
    }
    result += word;
    line += wordWidth;
    i = end;
  }
  return result;
}

} // namespace vexxed
