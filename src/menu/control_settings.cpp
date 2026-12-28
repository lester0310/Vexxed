#include "control_settings.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace vexxed {
namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(KeyCode::Count)> kKeyNames = {
    "Space", "E", "Q", "G", "Z", "Tab", "R", "N", "F", "C", "X", "V", "B", "T", "J", "K", "L",
    "LShift", "LCtrl", "Enter", "Backspace", "MouseLeft", "MouseRight"};

template <typename Settings, typename Visit> void ForAll(Settings& settings, const Visit& visit) {
  const auto between = [](int low, int high) { return [low, high](int value) { return value >= low && value <= high; }; };
  const auto isYesOrNo = between(0, 1);
  visit("camera-sensitivity", settings.cameraSensitivity, between(50, 200));
  visit("invert-camera-x", settings.invertCameraX, isYesOrNo);
  visit("invert-camera-y", settings.invertCameraY, isYesOrNo);
  visit("stick-deadzone", settings.stickDeadzone, between(5, 40));
  visit("controller-rumble", settings.controllerRumble, isYesOrNo);
  visit("controller-layout", settings.controllerLayout, between(0, 1));
}

template <typename Settings, typename Visit> void ForAllKeys(Settings& settings, const Visit& visit) {
  visit("key-jump", settings.keyJump);
  visit("key-attack", settings.keyAttack);
  visit("key-crouch", settings.keyCrouch);
  visit("key-claws", settings.keyClaws);
  visit("key-look", settings.keyLook);
  visit("key-behind", settings.keyBehind);
  visit("key-reset", settings.keyReset);
  visit("key-fly", settings.keyFly);
}

} // namespace

std::string_view KeyName(KeyCode code) {
  const auto idx = static_cast<std::size_t>(code);
  return idx < kKeyNames.size() ? kKeyNames[idx] : "Space";
}

std::optional<KeyCode> ParseKeyCode(std::string_view name) {
  for (std::size_t i = 0; i < kKeyNames.size(); ++i)
    if (kKeyNames[i] == name)
      return static_cast<KeyCode>(i);
  return std::nullopt;
}

ControlSettings ControlSettings::Parse(std::string_view text) {
  ControlSettings settings;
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
    if (const auto key = ParseKeyCode(value)) {
      ForAllKeys(settings, [&](std::string_view wanted, KeyCode& setting) {
        if (name == wanted)
          setting = *key;
      });
      continue;
    }
    int number = 0;
    const auto [last, problem] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (problem != std::errc() || last != value.data() + value.size())
      continue;
    ForAll(settings, [&]<typename Value>(std::string_view wanted, Value& setting, const auto& isAllowed) {
      if (name == wanted && isAllowed(number))
        setting = static_cast<Value>(number);
    });
  }
  return settings;
}

std::string ControlSettings::ToText() const {
  std::string text;
  ForAll(*this, [&](const char* name, int value, const auto&) { text += name + (" " + std::to_string(value)) + "\n"; });
  ForAllKeys(*this, [&](const char* name, KeyCode key) { text += std::string(name) + " " + std::string(KeyName(key)) + "\n"; });
  return text;
}

float RescaleStickAxis(float raw, float maxValue, int deadzonePercent) {
  if (maxValue <= 0.0f)
    return 0.0f;
  const float normalized = std::clamp(raw / maxValue, -1.0f, 1.0f);
  const float deadzone = std::clamp(static_cast<float>(deadzonePercent) / 100.0f, 0.0f, 0.9f);
  const float magnitude = std::fabs(normalized);
  if (magnitude <= deadzone)
    return 0.0f;
  const float scaled = std::min((magnitude - deadzone) / (1.0f - deadzone), 1.0f);
  return normalized < 0.0f ? -scaled : scaled;
}

} // namespace vexxed
