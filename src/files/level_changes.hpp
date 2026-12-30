// The changes that a mod makes to the objects and paths of a level of the game, without the rest of that level.
//
// They are in a text file (JSON) beside the place of the level's list: data\levels\...\ac1.ati.changes for ac1.ati. The level editor writes
// it. Each entry of the list has a number, its place in the original. The file holds the parts of the entries that are different, the
// numbers of those that are gone, and the new ones. GameFiles puts the changes of all mods into the original when it reads the list.
#pragma once

#include "mods.hpp"
#include "text_document.hpp"

#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

constexpr std::string_view kChangesEnding = ".changes"; // after the name of the list

nlohmann::json WriteNode(const TextNode& node);
TextNode ReadNode(const nlohmann::json& from); // throws a std::exception if it is damaged
// The parts that are different: where they are, and how they are now
nlohmann::json CompareNodes(const TextNode& before, const TextNode& now);
// Names and texts of the files are bytes, not UTF-8.
nlohmann::json WriteBytes(const std::string& text);

struct LevelChanges {
  struct Part {
    std::vector<std::size_t> at; // the way to it, from the entry on
    TextNode node;
  };
  struct Entry {
    std::size_t number = 0;
    std::string name;
    std::vector<Part> parts; // of one that is gone: none
    bool isRemoved = false;
  };
  std::uint32_t original = 0; // the checksum of the level's list that they belong to
  std::vector<Entry> entries;
  std::vector<TextNode> added;

  static std::optional<LevelChanges> Read(const std::string& text); // nothing if it is damaged
};

// `mods`: the weakest first. Where two change the same part, the stronger one counts. New objects of two mods can have the same ID; then
// those of the stronger one get others. Returns nothing if `list` is not the one that the changes belong to.
std::optional<std::vector<std::uint8_t>> ApplyLevelChanges(const std::vector<std::uint8_t>& list, const std::vector<LevelChanges>& mods);

// Two mods that change the same thing in a level
struct LevelClash {
  std::size_t weaker, stronger; // numbers of the mods
  std::string level;            // the name of its list
  std::string object;           // empty: one of them replaces the whole list
};
// `mods`: the weakest first. Those that are off do not count.
std::vector<LevelClash> FindLevelClashes(const std::vector<ModInfo>& mods);

} // namespace vexxed
