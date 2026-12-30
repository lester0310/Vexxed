// What the editor saves: the changes to each level, in a text file that people can read, and the mod that the game plays.
//
// A project does not hold the files of the game, only what is different: for each changed object the parts that changed. So it needs the
// same disc again when it is opened.
#pragma once

#include "level_document.hpp"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed::editor {

struct EditedLevel {
  std::string list; // the name of its .ati file
  LevelDocument document;
};

struct Project {
  std::string name = "My Vexx level";
  std::string author, description; // for the pages of the menu
  std::string openLevel; // the .atr file that was open last
  std::map<std::string, EditedLevel> levels; // by the names of their .atr files

  // Reads a level from the disc.
  using OpenLevel = std::function<std::optional<EditedLevel>(const std::string& level, std::string& error)>;

  std::string Write() const;
  // Returns nothing, and a message in `error`, if it does not fit the disc.
  static std::optional<Project> Read(const std::string& text, const OpenLevel& open, std::string& error);
  bool IsChanged() const; // whether any level is different from that of the game
};

nlohmann::json ChangesOf(const LevelDocument& document);
bool ApplyChanges(const nlohmann::json& changes, LevelDocument& document, std::string& error);

// Makes `folder` a mod with all changed and new levels. It must be new or empty, or a mod that this has made before; then it is brought up to date.
// `build`: makes the files of a level that is not from the game, see world.hpp, and those of the player's own models, whose objects it can change.
using BuildLevel = std::function<std::optional<std::map<std::string, std::vector<std::uint8_t>>>(const std::string& level, LevelDocument& document, std::string& error)>;
bool ExportMod(const Project& project, const std::filesystem::path& folder, const BuildLevel& build, std::string& error);

// The old file stays if the new one cannot be written completely.
bool WriteWholeFile(const std::filesystem::path& file, const std::vector<std::uint8_t>& contents, std::string& error);
std::optional<std::string> ReadWholeFile(const std::filesystem::path& file, std::string& error);
// A name for a folder, made of the name of a project
std::string FolderName(const std::string& name);

} // namespace vexxed::editor
