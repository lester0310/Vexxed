// What the player has chosen for the port itself: things that the original did not have, or left to the console. They are kept in a
// small text file beside the saved games. Each line is a name and a number.
#pragma once

#include <filesystem>
#include <string>

namespace vexxed {

struct Settings {
  int language = 0; // see LevelLinks::Language; 0: the player has not chosen one yet
  bool isWide = true;
  bool isFullScreen = false;

  // Names that it does not know, and numbers that make no sense, are left out.
  static Settings Parse(const std::string& text);
  std::string Write() const;

  // Without the file: the first values
  static Settings Load(const std::filesystem::path& file);
  bool Save(const std::filesystem::path& file) const;

  bool operator==(const Settings&) const = default;
};

} // namespace vexxed
