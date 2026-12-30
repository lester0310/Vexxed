// What the player's words for the objects of the game are: groups for lists and colours, and names for the settings that are known.
#pragma once

#include "files/vector.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed::editor {

enum class Kind { Enemy, Boss, Character, Pickup, Platform, Own, Prop, Device, Trigger, Camera, Light, Sound, Start, Path, Screen, Other, Count };
constexpr std::size_t kKinds = static_cast<std::size_t>(Kind::Count);

struct KindInfo {
  const char* name;
  std::array<std::uint8_t, 3> color;
  bool isHelper; // the game never shows it
};
const KindInfo& InfoOf(Kind kind);
// `type`: the file of the type, such as data\actors\creatures\puggle\puggle.atr
Kind KindOf(std::string_view type);
// "soul jar blue" for ...\souljarblue\souljarblue.atr. Only as good as the name of the file
std::string LabelOf(std::string_view type);

struct SettingInfo {
  const char* name;  // in capital letters, as in the files
  const char* label;
  const char* help;
  bool isAddable = false; // the port or the game reads it from any object, so that it can be added
  bool isWhole = false;   // a whole number
  float usual = 0;        // a value to begin with
};
// Null for one that is not known. Its name is shown as it is then.
const SettingInfo* FindSetting(std::string_view name);
std::vector<SettingInfo> AddableSettings();

} // namespace vexxed::editor
