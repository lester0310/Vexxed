#include "control_settings.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>

namespace vexxed {
namespace {

struct Key {
  std::string_view name;
  int number; // see KeyNumber
};
// The first ones are those of KeyCode, in its order.
constexpr Key kKeys[] = {
    {"Space", 44}, {"E", 8}, {"Q", 20}, {"G", 10}, {"Z", 29}, {"Tab", 43}, {"R", 21}, {"N", 17}, {"F", 9}, {"C", 6}, {"X", 27}, {"V", 25},
    {"B", 5}, {"T", 23}, {"J", 13}, {"K", 14}, {"L", 15}, {"LShift", 225}, {"LCtrl", 224}, {"Enter", 40}, {"Backspace", 42},
    {"MouseLeft", -1}, {"MouseRight", -3},
    {"H", 11}, {"I", 12}, {"M", 16}, {"O", 18}, {"U", 24}, {"Y", 28},
    {"1", 30}, {"2", 31}, {"3", 32}, {"4", 33}, {"5", 34}, {"6", 35}, {"7", 36}, {"8", 37}, {"9", 38}, {"0", 39},
    {"Minus", 45}, {"Equals", 46}, {"LeftBracket", 47}, {"RightBracket", 48}, {"Backslash", 49}, {"Semicolon", 51}, {"Quote", 52},
    {"Comma", 54}, {"Period", 55}, {"Slash", 56}, {"CapsLock", 57},
    {"F1", 58}, {"F2", 59}, {"F4", 61}, {"F5", 62}, {"F6", 63}, {"F7", 64}, {"F8", 65}, {"F9", 66}, {"F11", 68}, {"F12", 69},
    {"Insert", 73}, {"Home", 74}, {"PageUp", 75}, {"Delete", 76}, {"End", 77}, {"PageDown", 78},
    {"Keypad1", 89}, {"Keypad2", 90}, {"Keypad3", 91}, {"Keypad4", 92}, {"Keypad5", 93}, {"Keypad6", 94}, {"Keypad7", 95},
    {"Keypad8", 96}, {"Keypad9", 97}, {"Keypad0", 98}, {"KeypadEnter", 88},
    {"RShift", 229}, {"RCtrl", 228}, {"LAlt", 226}, {"RAlt", 230},
    {"MouseMiddle", -2}, {"Mouse4", -4}, {"Mouse5", -5}};
static_assert(kKeys[static_cast<int>(KeyCode::MouseRight)].name == "MouseRight");

template <typename Settings, typename Visit> void ForAll(Settings& settings, const Visit& visit) {
  const auto between = [](int low, int high) { return [low, high](int value) { return value >= low && value <= high; }; };
  const auto isYesOrNo = between(0, 1);
  visit("camera-sensitivity", settings.cameraSensitivity, between(50, 200));
  visit("invert-camera-x", settings.invertCameraX, isYesOrNo);
  visit("invert-camera-y", settings.invertCameraY, isYesOrNo);
  visit("mouse-sensitivity", settings.mouseSensitivity, between(50, 200));
  visit("invert-mouse-x", settings.invertMouseX, isYesOrNo);
  visit("invert-mouse-y", settings.invertMouseY, isYesOrNo);
  visit("stick-deadzone", settings.stickDeadzone, between(5, 40));
  visit("controller-rumble", settings.controllerRumble, isYesOrNo);
  visit("controller-layout", settings.controllerLayout, between(0, 1));
  visit("touch-buttons", settings.touchButtons, between(0, 2));
  visit("touch-size", settings.touchSize, between(80, 140));
  visit("touch-opacity", settings.touchOpacity, between(30, 100));
  visit("touch-vibration", settings.touchVibration, isYesOrNo);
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
  const auto index = static_cast<std::size_t>(code);
  return index < std::size(kKeys) ? kKeys[index].name : kKeys[0].name;
}

int KeyNumber(KeyCode code) {
  const auto index = static_cast<std::size_t>(code);
  return index < std::size(kKeys) ? kKeys[index].number : 0;
}

std::optional<KeyCode> ParseKeyCode(std::string_view name) {
  for (std::size_t i = 0; i < std::size(kKeys); ++i)
    if (kKeys[i].name == name)
      return static_cast<KeyCode>(i);
  return std::nullopt;
}

std::optional<KeyCode> KeyOfNumber(int number) {
  for (std::size_t i = 0; i < std::size(kKeys); ++i)
    if (kKeys[i].number == number)
      return static_cast<KeyCode>(i);
  return std::nullopt;
}

bool IsKeptByTheGame(int number) {
  // W A S D, the arrows, P, Escape, the key left of 1 (two places), F3 and F10
  for (const int kept : {26, 4, 22, 7, 79, 80, 81, 82, 19, 41, 53, 100, 60, 67})
    if (number == kept)
      return true;
  return false;
}

ControlSettings ControlSettings::Parse(std::string_view text) {
  ControlSettings settings;
  bool hasSpeed = false, hasX = false, hasY = false; // of the mouse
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
    if (name.starts_with("key-")) { // "1" is the name of a key here, and a number elsewhere
      if (const auto key = ParseKeyCode(value))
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
      if (name == wanted && isAllowed(number)) {
        setting = static_cast<Value>(number);
        hasSpeed |= name == "mouse-sensitivity";
        hasX |= name == "invert-mouse-x";
        hasY |= name == "invert-mouse-y";
      }
    });
  }
  if (!hasSpeed)
    settings.mouseSensitivity = settings.cameraSensitivity;
  if (!hasX)
    settings.invertMouseX = settings.invertCameraX;
  if (!hasY)
    settings.invertMouseY = settings.invertCameraY;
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
