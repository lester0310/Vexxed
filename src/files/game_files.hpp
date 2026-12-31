// Finds the game's files by name: in the main archive, and in the archives inside it.
//
// The main archive holds one more archive for each part of the game (data\precachelists\autolists).
// Most models and many textures exist only there. The same file is often in several of them.
// Files of another console are translated when they are read: see other_consoles.hpp.
#pragma once

#include "tree_archive.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

class GameFiles {
public:
  explicit GameFiles(TreeArchive archive);

  // Registers a loose-file mod overlay directory. Later folders take priority over earlier ones and over the disc.
  void AddModFolder(const std::filesystem::path& folder);
  void SetModFolders(std::vector<std::filesystem::path> folders) { m_modFolders = std::move(folders); }
  const std::vector<std::filesystem::path>& ModFolders() const { return m_modFolders; }

  const TreeArchive& Main() const { return m_main; }
  // The files of the main archive whose name is known. The developers left a list of them in it. On the PlayStation 2 there is none, so
  // there the names come from the list of levels and from the lists of what each level needs.
  const std::map<std::string, TreeArchive::Entry>& Names() const { return m_names; }
  // The archives inside the main one. Opens them on first use.
  const std::vector<TreeArchive>& Inner();

  bool Has(const std::string& name);
  bool IsFromMod(const std::string& name) const { return ReadFromMods(name, nullptr).has_value(); }
  // Returns nothing, and a message in `error`, if the file does not exist or is damaged.
  // Lists of levels (.ati) also get the changes of the mods, see level_changes.hpp.
  std::optional<std::vector<std::uint8_t>> Read(const std::string& name, std::string& error);
  // The same without the mods.
  std::optional<std::vector<std::uint8_t>> ReadFromDisc(const std::string& name, std::string& error);
  // A file of an inner archive, whose name is not known. An empty `error` means that the disc is damaged there.
  std::optional<std::vector<std::uint8_t>> ReadUnnamed(const TreeArchive& archive, const TreeArchive::Entry& entry, std::string& error) const;

private:
  // The file of the strongest mod that has it. `changes`: gets the places of those files of stronger mods that only change it, the weakest first
  std::optional<std::vector<std::uint8_t>> ReadFromMods(const std::string& name, std::vector<std::filesystem::path>* changes) const;

  TreeArchive m_main;
  std::map<std::string, TreeArchive::Entry> m_names;
  std::optional<std::vector<TreeArchive>> m_inner;
  std::vector<std::filesystem::path> m_modFolders;
};

} // namespace vexxed
