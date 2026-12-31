// The player's words for the settings of objects and for the parameters of links, and how the panel shows them.
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed::editor {

struct Choice {
  long long value; // one bit for Show::Bits
  const char* label;
};

enum class Show {
  Number, // or a text, as it is in the file
  Choice, // one of the choices
  Bits,   // any of the choices: their values are added up
  Switch, // 0 or 1
  Color,  // one number, with red in the lowest byte
};

struct SettingInfo {
  const char* name; // in capital letters, as in the files
  const char* label;
  const char* help;
  bool isAddable = false; // the port or the game reads it from any object, so that it can be added
  bool isWhole = false;   // a whole number
  float usual = 0;        // a value to begin with
  Show show = Show::Number;
  std::span<const Choice> choices = {};
  const char* none = "Nothing"; // for Show::Bits, if no bit is set
};

// Null for one that is not known. Its name is shown as it is then.
// `link`: the kind of the cause or event that has it, such as "Entered", or empty for a setting of an object. The same letters mean
// something else in each kind.
const SettingInfo* FindSetting(std::string_view name, std::string_view link = {});
std::vector<SettingInfo> AddableSettings();

// "Vexx, Enemies + 1024": what is not in the choices stays a number
std::string DescribeValue(const SettingInfo& info, long long value);

} // namespace vexxed::editor
