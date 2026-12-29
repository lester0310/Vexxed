#include "graphics_settings.hpp"

#include <algorithm>
#include <charconv>

namespace vexxed {
namespace {

// Calls `visit(name, value, isAllowed)` for each setting that is a number or a yes.
template <typename Settings, typename Visit> void ForAll(Settings& settings, const Visit& visit) {
  const auto oneOf = [](const auto& choices) {
    return [&choices](int value) { return std::find(choices.begin(), choices.end(), value) != choices.end(); };
  };
  const auto between = [](int low, int high) { return [low, high](int value) { return value >= low && value <= high; }; };
  const auto isYesOrNo = between(0, 1);
  visit("fullscreen", settings.isFullscreen, isYesOrNo);
  visit("window-width", settings.windowWidth, between(320, 16384));
  visit("window-height", settings.windowHeight, between(240, 16384));
  visit("picture-shape", settings.shape, oneOf(kShapeChoices));
  visit("lines", settings.lines, oneOf(kLineChoices));
  visit("most-frames", settings.mostFrames, oneOf(kFrameChoices));
  visit("vsync", settings.waitsForScreen, isYesOrNo);
  visit("edge-samples", settings.edgeSamples, oneOf(kEdgeChoices));
  visit("texture-samples", settings.textureSamples, oneOf(kTextureChoices));
  visit("shadow-lines", settings.shadowLines, oneOf(kShadowChoices));
  visit("move-distance", settings.moveDistance, oneOf(kDistanceChoices));
  visit("field-of-view", settings.fieldOfView, between(50, 90));
  visit("brightness", settings.brightness, between(50, 150));
  visit("bloom", settings.bloom, oneOf(kBloomChoices));
  visit("blur", settings.hasBlur, isYesOrNo);
  visit("turning-reflections", settings.turnsReflections, isYesOrNo);
  visit("lava-glow", settings.hasLavaGlow, isYesOrNo);
  visit("shake", settings.shake, between(0, 100));
  visit("numbers", settings.shownNumbers, between(0, 2));
}

} // namespace

GraphicsSettings GraphicsSettings::Parse(std::string_view text) {
  GraphicsSettings settings;
  while (!text.empty()) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    std::string_view line = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    if (line.ends_with('\r'))
      line.remove_suffix(1);
    const std::size_t space = line.find(' ');
    if (space == std::string_view::npos)
      continue;
    const std::string_view name = line.substr(0, space), value = line.substr(space + 1);
    if (name == "system" && value.size() < 20)
      settings.system = value;
    int number = 0;
    const auto [last, problem] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (problem != std::errc() || last != value.data() + value.size())
      continue;
    if (name == "wide" && number == 0) // how an older version asked for 4:3
      settings.shape = 1;
    ForAll(settings, [&]<typename Value>(std::string_view wanted, Value& setting, const auto& isAllowed) {
      if (name == wanted && isAllowed(number))
        setting = static_cast<Value>(number);
    });
  }
  return settings;
}

std::string GraphicsSettings::ToText() const {
  std::string text;
  ForAll(*this, [&](const char* name, int value, const auto&) { text += name + (" " + std::to_string(value)) + "\n"; });
  if (!system.empty())
    text += "system " + system + "\n";
  return text;
}

void SetQuality(GraphicsSettings& settings, std::size_t number) {
  const GraphicsQuality& quality = kQualities[number];
  settings.lines = quality.lines;
  settings.edgeSamples = quality.edgeSamples;
  settings.textureSamples = quality.textureSamples;
  settings.shadowLines = quality.shadowLines;
  settings.moveDistance = quality.moveDistance;
}

std::optional<std::size_t> FindQuality(const GraphicsSettings& settings) {
  for (std::size_t i = 0; i < kQualities.size(); ++i) {
    GraphicsSettings wanted = settings;
    SetQuality(wanted, i);
    if (wanted == settings)
      return i;
  }
  return std::nullopt;
}

} // namespace vexxed
