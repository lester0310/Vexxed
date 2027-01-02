// What the player has chosen for the port itself: things that the original did not have, or left to the console. They are kept in a
// small text file beside the saved games. Each line is a name and a value.
#pragma once

#include "menu/control_settings.hpp"
#include "menu/graphics_settings.hpp"

#include <filesystem>
#include <string>

namespace vexxed {

struct Settings {
  int language = 0; // see LevelLinks::Language; 0: the player has not chosen one yet
  GraphicsSettings graphics;
  ControlSettings controls;
  bool looksForUpdates = true; // asks GitHub at the start, see docs/notes/updates.md

  // Names that it does not know, and values that make no sense, are left out.
  static Settings Parse(const std::string& text);
  std::string Write() const;

  // Without the file: the first values
  static Settings Load(const std::filesystem::path& file);
  // All or nothing: a file from before stays if the new one cannot be finished.
  bool Save(const std::filesystem::path& file) const;

  bool operator==(const Settings&) const = default;
};

} // namespace vexxed
