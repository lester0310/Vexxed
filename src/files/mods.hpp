// Loose-file mod discovery and safe path resolution for GameFiles.
//
// Each mod is a directory containing files matching the game's data/ tree (for example:
// mods/my-mod/data/textures/particle/gloop/blood_ball001.tgax). An optional mod.txt can set:
//   name My Mod
//   author Someone
//   description What it changes
//   enabled false
//
// Where two mods have the same file, the stronger mod counts. The file order.txt beside the mods has the names of their folders, the
// strongest first; the Mods menu writes it. Mods that are not in it are stronger than those that are. Among them, the later name wins.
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

// Finds all mod subdirectories inside `modsDir`, also those that are off, the weakest first. Folders whose name starts with a dot do not
// count. Missing or unreadable directories return an empty list.
std::vector<ModInfo> ListMods(const std::filesystem::path& modsDir);
// Only those that are on.
std::vector<ModInfo> DiscoverMods(const std::filesystem::path& modsDir);

// Switches a mod on or off in its mod.txt. The other lines stay as they are.
bool SetModEnabled(ModInfo& mod, bool enabled, std::string& error);
// `mods`: the weakest first
bool SaveModOrder(const std::filesystem::path& modsDir, const std::vector<ModInfo>& mods, std::string& error);

// Paths are UTF-8 in our files and on the screen, on every system.
std::string PathToText(const std::filesystem::path& path);
std::filesystem::path TextToPath(std::string_view text);

// Safely maps a game path (e.g. "data\\textures\\foo.tgax" or "data/textures/foo.tgax") to a file inside `root`.
// Returns std::nullopt if the path attempts directory traversal (..), contains drive prefixes, or is empty.
std::optional<std::filesystem::path> ResolveModPath(const std::filesystem::path& root, std::string_view gamePath);

} // namespace vexxed
