// Loose-file mod discovery and safe path resolution for GameFiles.
//
// Each mod is a directory containing files matching the game's data/ tree (for example:
// mods/my-mod/data/textures/particle/gloop/blood_ball001.tgax). An optional mod.txt can set:
//   name My Mod
//   author Someone
//   description What it changes
//   enabled false
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct ModInfo {
  std::filesystem::path root;
  std::string name;
  std::string author;
  std::string description;
  bool enabled = true;
};

// Reads metadata from `root/mod.txt` if present; otherwise uses the directory name and enabled=true.
ModInfo ReadModInfo(const std::filesystem::path& root);

// Finds enabled mod subdirectories inside `modsDir`, sorted alphabetically by folder name.
// Missing or unreadable directories return an empty list.
std::vector<ModInfo> DiscoverMods(const std::filesystem::path& modsDir);

// Safely maps a game path (e.g. "data\\textures\\foo.tgax" or "data/textures/foo.tgax") to a file inside `root`.
// Returns std::nullopt if the path attempts directory traversal (..), contains drive prefixes, or is empty.
std::optional<std::filesystem::path> ResolveModPath(const std::filesystem::path& root, std::string_view gamePath);

} // namespace vexxed
