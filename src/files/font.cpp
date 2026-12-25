#include "font.hpp"

#include "part_file.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

constexpr std::size_t kFewestLetters = 128; // '?' and 'A' must exist

} // namespace

std::optional<Font> Font::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  Part sizes, places, texture;
  for (const Part& part : *parts) {
    if (part.name == "WDHT")
      sizes = part;
    else if (part.name == "UV")
      places = part;
    else if (part.name == "Txtr")
      texture = part;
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

  font.textureName = texture.data ? NameOnDisc(texture.data, texture.size) : "";
  if (font.textureName.empty())
    return fail("the font does not name its texture");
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
