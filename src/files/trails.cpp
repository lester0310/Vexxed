#include "trails.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

// The next word, mark or text in quotes. Empty at the end.
std::string_view Next(std::string_view& rest) {
  constexpr std::string_view kSpaces = " \t\r\n,", kMarks = "*=[]{}";
  rest.remove_prefix(std::min(rest.find_first_not_of(kSpaces), rest.size()));
  if (rest.empty())
    return {};
  std::size_t size = 1;
  if (rest[0] == '"') {
    size = rest.find('"', 1);
    size = size == std::string_view::npos ? rest.size() : size + 1;
  } else if (kMarks.find(rest[0]) == std::string_view::npos) {
    size = std::min(rest.find_first_of(" \t\r\n,*=[]{}\""), rest.size());
  }
  const std::string_view word = rest.substr(0, size);
  rest.remove_prefix(size);
  return word;
}

struct Value { // *NAME = ...
  std::string_view name;
  std::string text;
  std::vector<double> numbers;
  bool isText = false;
};

bool ReadNumber(std::string_view word, double& out) {
  const std::string text(word);
  char* end = nullptr;
  out = std::strtod(text.c_str(), &end);
  return !text.empty() && *end == '\0' && std::isfinite(out);
}

// After the *
bool ReadValue(std::string_view& rest, Value& out) {
  out = {Next(rest), {}, {}, false};
  std::string_view word = Next(rest);
  std::optional<double> count;
  if (word == "[") {
    if (!ReadNumber(Next(rest), count.emplace()) || Next(rest) != "]")
      return false;
    word = Next(rest);
  }
  if (out.name.empty() || word != "=")
    return false;
  word = Next(rest);
  double number = 0;
  if (word.size() >= 2 && word.front() == '"' && word.back() == '"') {
    out.text = word.substr(1, word.size() - 2);
    out.isText = true;
    return !count;
  }
  if (!count) {
    out.numbers.push_back(0);
    return ReadNumber(word, out.numbers[0]);
  }
  if (word != "{")
    return false;
  while ((word = Next(rest)) != "}") {
    if (out.numbers.size() >= 8 || !ReadNumber(word, number))
      return false;
    out.numbers.push_back(number);
  }
  return static_cast<double>(out.numbers.size()) == *count;
}

template <typename Enum> bool Choose(Enum& out, double number, int count) {
  if (number < 0 || number >= count || number != std::floor(number))
    return false;
  out = static_cast<Enum>(static_cast<int>(number));
  return true;
}

bool Set(TrailSettings& out, const Value& value) {
  const std::string_view name = value.name;
  if (name == "TEXTURE_NAME" || name == "HOTPOINT_NAME") {
    (name == "TEXTURE_NAME" ? out.texture : out.hotPoint) = value.text;
    return value.isText;
  }
  if (value.isText || value.numbers.empty())
    return false;
  if (name == "SIDE_COLOR_START" || name == "SIDE_COLOR_END") {
    auto& colors = name == "SIDE_COLOR_START" ? out.startColors : out.endColors;
    for (std::size_t i = 0; i < value.numbers.size(); ++i) {
      if (value.numbers[i] < -2147483648.0 || value.numbers[i] > 4294967295.0)
        return false;
      const auto bits = static_cast<std::uint32_t>(static_cast<std::int64_t>(value.numbers[i]));
      colors[i] = {static_cast<std::uint8_t>(bits >> 16), static_cast<std::uint8_t>(bits >> 8), static_cast<std::uint8_t>(bits), static_cast<std::uint8_t>(bits >> 24)};
    }
    return value.numbers.size() == colors.size();
  }
  if (name == "TEXTURE_BITSET") { // one bit for each picture
    int count = 0;
    for (const double number : value.numbers) {
      if (number < 0 || number > 4294967295.0)
        return false;
      count += std::popcount(static_cast<std::uint32_t>(number));
    }
    out.pictures = count;
    return count > 0;
  }
  const double number = value.numbers[0];
  const auto value32 = static_cast<float>(number);
  const std::pair<std::string_view, float*> kNumbers[] = {
      {"SIZE_START", &out.startSize}, {"SIZE_END", &out.endSize}, {"TIME_FADE_ALL", &out.fadeOut}, {"TIME_END_ALL", &out.lifetime},
      {"TIME_END_SEG", &out.partLifetime}, {"TIME_FADE_SEG", &out.partFadeOut}, {"TEX_WIDTH", &out.textureWidth}, {"TILES", &out.tiles},
      {"TEX_FPS", &out.picturesPerSecond}, {"SAMPLE_FPS", &out.samplesPerSecond}};
  for (const auto& [text, place] : kNumbers) {
    if (name == text) {
      *place = value32;
      return true;
    }
  }
  const std::pair<std::string_view, bool*> kSwitches[] = {
      {"FADE_ALL", &out.fades}, {"USE_ROTATE", &out.turns}, {"USE_SCALE", &out.scales}, {"USE_COLOR", &out.usesColors},
      {"USE_VERT_ALPHA", &out.usesOpacities}, {"USE_SPLINES", &out.isSmooth}, {"ALIGN_SCREEN", &out.facesCamera}};
  for (const auto& [text, place] : kSwitches) {
    if (name == text) {
      *place = number != 0;
      return true;
    }
  }
  if (name == "START_ALPHA_ALL") {
    out.opacity = value32 / 255;
    return true;
  }
  if (name == "VERTS")
    return Choose(out.corners, number, 9);
  if (name == "SHAPE")
    return Choose(out.shape, number, 2);
  if (name == "TYPE")
    return Choose(out.stretch, number, 3);
  if (name == "TEXBLENDTYPE")
    return Choose(out.blend, number, 3);
  if (name == "SWIPE_TYPE")
    return Choose(out.side, number, 3);
  if (name == "PLAY_TYPE") // the original knows six more, but the file does not use them
    return Choose(out.startsAnywhere, number, 2);
  if (name == "TEXTYPE") {
    out.hasTexture = number != 2;
    return number >= 0 && number <= 2;
  }
  return false;
}

// What does not fit together does nothing in the original too.
bool Finish(TrailSettings& out) {
  const bool isRibbon = out.shape == TrailSettings::Shape::Ribbon;
  if (isRibbon ? out.corners < 2 || out.corners % 2 != 0 : out.corners < 3)
    return false;
  out.facesCamera = out.facesCamera && isRibbon && out.corners == 2;
  if (!isRibbon || out.corners != 2 || out.facesCamera)
    out.side = TrailSettings::Side::Both;
  return out.partLifetime > 0 && out.samplesPerSecond > 0 && out.textureWidth > 0 && out.tiles > 0;
}

} // namespace

std::optional<std::vector<TrailSettings>> TrailSettings::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  std::string_view rest(reinterpret_cast<const char*>(file.data()), file.size());
  std::vector<TrailSettings> out;
  const auto fail = [&](const std::string& what) {
    error = "The trail " + (out.empty() ? std::string("file") : out.back().name) + " is not valid: " + what;
    return std::nullopt;
  };
  for (std::string_view word = Next(rest); !word.empty(); word = Next(rest)) {
    Value value;
    if (word != "*" || !ReadValue(rest, value) || value.name != "SWOOSH" || !value.isText || Next(rest) != "{")
      return fail("the start of a trail");
    out.emplace_back().name = value.text;
    while ((word = Next(rest)) != "}") {
      if (word != "*" || !ReadValue(rest, value) || !Set(out.back(), value))
        return fail(std::string(value.name));
    }
    if (!Finish(out.back()))
      return fail("the shape or a time");
  }
  if (out.empty())
    return fail("it is empty");
  return out;
}

} // namespace vexxed
