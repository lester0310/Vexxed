// Finds, checks and installs the .glb files that take the place of the game's models. The game, vexxed-files and Vexxed Explorer all use
// this, so what one of them accepts, the others accept too.
#pragma once

#include "files/game_files.hpp"
#include "mods/glb_loader.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class GlbFile {
public:
  // Returns nothing, and a message in `error`, if the file cannot be read. `files` must stay as long as this.
  static std::optional<GlbFile> Open(GameFiles& files, const std::filesystem::path& path, std::string& error);

  // `name`: the model of the game that it replaces, for example data\actors\creatures\vexx\vexx.atf.
  std::optional<GlbModel> LoadModel(const std::string& name, std::string& error) const;         // .mtf
  std::optional<GlbCharacter> LoadCharacter(const std::string& name, std::string& error) const; // .atf
  // For an object that the game draws with effects only, such as a shard: there is no model that it takes the place of.
  std::optional<GlbModel> LoadNewModel(const std::string& name, std::string& error) const; // .atr
  // Only what one of the two says about the file.
  std::optional<GlbReport> Check(const std::string& name, std::string& error) const;

private:
  GlbFile(GameFiles& files, std::filesystem::path path, std::vector<std::uint8_t> data) : m_files(&files), m_path(std::move(path)), m_data(std::move(data)) {}

  std::optional<std::vector<std::uint8_t>> ReadOriginal(const std::string& name, std::string& error) const;
  GlbPictures Pictures() const;

  GameFiles* m_files;
  std::filesystem::path m_path;
  std::vector<std::uint8_t> m_data;
};

// Whether a .glb file can take the place of this file of the game.
bool CanReplace(const std::string& name);

// The place in the folder of a mod for the file that replaces a model. Nothing if the name is not one of a file inside the folder.
std::optional<std::filesystem::path> PlaceInMod(const std::filesystem::path& mod, const std::string& name);

// Checks the file, and copies it into the folder of a mod, with the pictures beside it that it uses. Makes the folder if it does not exist.
// A file that is there already is replaced only if the new one is complete. Returns what the check says.
std::optional<GlbReport> InstallGlb(GameFiles& files, const std::filesystem::path& source, const std::string& name, const std::filesystem::path& mod,
                                    std::string& error);

} // namespace vexxed
