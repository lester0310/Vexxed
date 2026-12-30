// Copies a mod from a folder or a .zip file, and finds the files in it that the game cannot use.
//
// A mod is a folder with a folder "data" in it, see files/mods.hpp. It may lie deeper in the folder or .zip file that the player chooses.
// Only mod.txt and what is in "data" is copied.
#pragma once

#include "files/game_files.hpp"
#include "files/mods.hpp"
#include "mods/glb_loader.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>

namespace vexxed {

struct CopiedMod {
  std::string folder; // the name that its folder should have
  ModInfo info;       // `root`: where it is now
};

using Progress = std::function<void(float part)>; // from 0 to 1

// `place`: an empty folder, or one that does not exist yet. It may be left half full after an error. `name`: of the file for the player, if
// the path does not have it, as with Android's picker.
std::optional<CopiedMod> CopyMod(const std::filesystem::path& source, const std::filesystem::path& place, const Progress& progress, const std::stop_token& stop,
                                 std::string& error, const std::string& name = {});

struct ModFileCheck {
  std::string name;  // of the game's file that it replaces
  std::string error; // why the game cannot use it; empty if it can
  std::string note;
  std::optional<GlbReport> report; // of a model
};

// Calls `tell` for each .glb and .png file. `files`: those of the disc
bool CheckMod(GameFiles& files, const std::filesystem::path& mod, const std::function<void(const ModFileCheck&)>& tell, const Progress& progress,
              const std::stop_token& stop);

} // namespace vexxed
