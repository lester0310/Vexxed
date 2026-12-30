#include "game_files.hpp"

#include "level_changes.hpp"
#include "mods.hpp"
#include "other_consoles.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

using Names = std::map<std::string, TreeArchive::Entry>;

// Calls `use` for each line of a text file of the archive.
template <typename Use>
void EachLine(const TreeArchive& archive, std::string_view file, Use&& use) {
  const TreeArchive::Entry* const entry = archive.Find(file);
  const auto text = entry ? archive.Read(*entry) : std::nullopt;
  if (!text)
    return;
  std::string line;
  for (const std::uint8_t letter : *text) {
    if (letter == '\n') {
      use(line);
      line.clear();
    } else if (letter != '\r') {
      line += static_cast<char>(letter);
    }
  }
  use(line);
}

bool AddName(const TreeArchive& archive, std::string_view name, Names& names) {
  const std::string clean = CleanFileName(name);
  const TreeArchive::Entry* const entry = archive.Find(clean);
  if (entry != nullptr)
    names.emplace(clean, *entry);
  return entry != nullptr;
}

// Without a list. The lists of the levels (.pcl) have lines such as *PR = "y:\data\textures\pickups\skull_flask.tgax".
Names FindNames(const TreeArchive& archive) {
  constexpr std::string_view kFolder = "data\\precachelists\\autolists\\", kRoot = "data\\";
  Names names;
  const auto quoted = [](const std::string& line) {
    const std::size_t start = line.find('"');
    const std::size_t end = start == std::string::npos ? start : line.find('"', start + 1);
    return end == std::string::npos ? std::string() : CleanFileName(std::string_view(line).substr(start + 1, end - start - 1));
  };
  const auto addLevel = [&](const std::string& level) {
    if (!level.starts_with(kRoot) || !level.ends_with(".atr"))
      return;
    const std::string stem = level.substr(0, level.size() - 4), own = stem.substr(stem.rfind('\\') + 1);
    for (const char* const ending : {".atr", ".ati", ".mtf"})
      AddName(archive, stem + ending, names);
    AddName(archive, std::string(kFolder) + own + "0.tre", names);
    const std::string list = std::string(kFolder) + own + ".pcl";
    if (!AddName(archive, list, names))
      return;
    EachLine(archive, list, [&](const std::string& entry) {
      const std::string name = quoted(entry);
      if (const std::size_t root = name.find(kRoot); root != std::string::npos)
        AddName(archive, name.substr(root), names);
    });
  };
  EachLine(archive, "game.txt", [&](const std::string& line) { addLevel(quoted(line)); });
  // The demo has no list of levels at all.
  for (const char* const level : {"_test\\erin\\demolevel_features\\demolevel_features", "_test\\erin\\demolevel_legalscreen\\demolevel_legalscreen",
                                  "frontend\\attractmode\\attractmode", "frontend\\hub_heartselect\\hub_heartselect", "frontend\\inventory\\inventory",
                                  "frontend\\ps2_demoscreen\\ps2_demoscreen", "frontend\\reconnectcontroller\\reconnectcontroller",
                                  "huds\\3dhudelements\\3dhudelements", "huds\\darbypopuphead\\darbypopuphead", "huds\\gameover\\gameover",
                                  "huds\\levelname\\levelname", "world1\\split\\ac1\\ac1", "world1\\sundial1\\sundial1", "world4\\gate_beta\\gate_beta"})
    addLevel(std::string("data\\levels\\") + level + ".atr");
  // The lists of saved values, which no other file names
  for (const char* const list : {"bootupsequence", "cheat", "creatures", "darbyhead", "demolevel", "frontend", "game", "hearts", "inventory", "memoryunit",
                                 "messagelevel", "multiplayer", "multirings", "options", "reiajournal", "savefile", "settings", "tests", "world1", "world2",
                                 "world3", "world4", "world5", "world6"})
    AddName(archive, std::string("data\\history\\") + list + ".hst", names);

  // Preview and prototype discs restrict game.txt to a handful of levels even when the archive still holds the rest of the game.
  // Scan precache lists (*PF) and compiled actor/level texts (\x01atr, \x01ati) in offset order to recover all remaining names.
  std::vector<const TreeArchive::Entry*> sorted;
  sorted.reserve(archive.Entries().size());
  for (const auto& entry : archive.Entries())
    if (entry.length >= 4 && entry.length <= 2u * 1024u * 1024u)
      sorted.push_back(&entry);
  std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->offset < b->offset; });

  const auto isPathChar = [](std::uint8_t c) { return c >= 32 && c < 127 && c != '"' && c != '<' && c != '>'; };
  const auto lowerAscii = [](std::uint8_t c) -> char { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); };

  for (const auto* entry : sorted) {
    std::array<std::uint8_t, 4> head{};
    if (!archive.Peek(*entry, head.data(), 4))
      continue;
    const bool isCompiled = head[0] == 1 && head[1] == 'a' && head[2] == 't' && (head[3] == 'r' || head[3] == 'i');
    const bool isPrecache = head[0] == '*' && head[1] == 'P' && head[2] == 'F' &&
                            (head[3] == ' ' || head[3] == '=' || head[3] == '\r' || head[3] == '\n' || head[3] == '\t');
    if (!isCompiled && !isPrecache)
      continue;
    const auto data = archive.Read(*entry);
    if (!data)
      continue;
    for (std::size_t i = 0; i + 5 < data->size(); ++i) {
      if (lowerAscii((*data)[i]) != 'd' || lowerAscii((*data)[i + 1]) != 'a' || lowerAscii((*data)[i + 2]) != 't' ||
          lowerAscii((*data)[i + 3]) != 'a' || ((*data)[i + 4] != '\\' && (*data)[i + 4] != '/'))
        continue;
      std::size_t end = i + 5;
      while (end < data->size() && end - i < 240 && isPathChar((*data)[end]))
        ++end;
      if (end <= i + 5)
        continue;
      const std::string candidate =
          CleanFileName(std::string_view(reinterpret_cast<const char*>(data->data() + i), end - i));
      if (AddName(archive, candidate, names) && candidate.starts_with("data\\levels\\") && candidate.ends_with(".atr"))
        addLevel(candidate);
      i = end;
    }
  }
  return names;
}

Names ReadNames(const TreeArchive& archive) {
  Names names;
  EachLine(archive, "tempfiles.txt", [&](const std::string& line) {
    // Lines look like C:\VexxDataGC_TreFiles\Data\...; the game's own names start after one of the backslashes.
    for (std::size_t root = line.find('\\'); root != std::string::npos; root = line.find('\\', root + 1))
      if (AddName(archive, line.substr(root + 1), names))
        return;
  });
  return names.empty() ? FindNames(archive) : names;
}

} // namespace

GameFiles::GameFiles(TreeArchive archive) : m_main(std::move(archive)), m_names(ReadNames(m_main)) {}

void GameFiles::AddModFolder(const std::filesystem::path& folder) {
  if (!folder.empty())
    m_modFolders.push_back(folder);
}

const std::vector<TreeArchive>& GameFiles::Inner() {
  if (!m_inner) {
    m_inner.emplace();
    constexpr std::string_view kFolder = "data\\precachelists\\autolists\\";
    for (const auto& [name, entry] : m_names) {
      std::string error;
      if (name.starts_with(kFolder) && name.ends_with(".tre")) {
        if (auto inner = m_main.OpenInner(entry, error))
          m_inner->push_back(std::move(*inner));
      }
    }
  }
  return *m_inner;
}

bool GameFiles::Has(const std::string& name) {
  for (auto it = m_modFolders.rbegin(); it != m_modFolders.rend(); ++it) {
    if (const auto path = ResolveModPath(*it, name)) {
      std::error_code ec;
      if (std::filesystem::is_regular_file(*path, ec))
        return true;
    }
  }
  if (m_main.Find(name) != nullptr)
    return true;
  for (const TreeArchive& archive : Inner()) {
    if (archive.Find(name) != nullptr)
      return true;
  }
  return false;
}

std::optional<std::vector<std::uint8_t>> GameFiles::ReadUnnamed(const TreeArchive& archive, const TreeArchive::Entry& entry, std::string& error) const {
  error.clear();
  auto data = archive.Read(entry);
  if (!data || m_main.MadeFor() == Console::GameCube)
    return data;
  const std::string_view ending = GuessEnding(*data);
  return ToGameCube(m_main.MadeFor(), ending, std::move(*data), error);
}

std::optional<std::vector<std::uint8_t>> GameFiles::ReadFromMods(const std::string& name, std::vector<std::filesystem::path>* changes) const {
  for (auto it = m_modFolders.rbegin(); it != m_modFolders.rend(); ++it) {
    std::error_code ec;
    if (const auto path = ResolveModPath(*it, name); path && std::filesystem::is_regular_file(*path, ec)) {
      std::ifstream in(*path, std::ios::binary);
      if (in)
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
      std::fprintf(stderr, "WARNING: This file of a mod cannot be read: %s\n", PathToText(*path).c_str());
    }
    if (changes)
      if (const auto path = ResolveModPath(*it, name + std::string(kChangesEnding)); path && std::filesystem::is_regular_file(*path, ec))
        changes->insert(changes->begin(), *path);
  }
  return std::nullopt;
}

std::optional<std::vector<std::uint8_t>> GameFiles::Read(const std::string& name, std::string& error) {
  std::vector<std::filesystem::path> places;
  auto whole = ReadFromMods(name, CleanFileName(name).ends_with(".ati") ? &places : nullptr);
  if (places.empty())
    return whole ? std::move(whole) : ReadFromDisc(name, error);
  std::vector<LevelChanges> all;
  for (const auto& path : places) {
    std::ifstream in(path, std::ios::binary);
    auto changes = LevelChanges::Read({std::istreambuf_iterator<char>(in), {}});
    if (changes)
      all.push_back(std::move(*changes));
    else
      std::fprintf(stderr, "WARNING: This file of a mod is damaged: %s\n", PathToText(path).c_str());
  }
  // They belong to the list of the game. If a weaker mod has a list of its own, the changes still count, and not that one.
  auto list = ReadFromDisc(name, error);
  const std::uint32_t sum = list ? Crc32(list->data(), list->size()) : 0;
  if (std::erase_if(all, [&](const LevelChanges& changes) { return !list || changes.original != sum; }) != 0)
    std::fprintf(stderr, "WARNING: The changes of a mod to %s were made for another version of the game\n", name.c_str());
  auto changed = all.empty() ? std::nullopt : ApplyLevelChanges(*list, all);
  if (!changed && !all.empty())
    std::fprintf(stderr, "WARNING: The changes of the mods do not fit to %s\n", name.c_str());
  return changed ? std::move(changed) : whole ? std::move(whole) : std::move(list);
}

std::optional<std::vector<std::uint8_t>> GameFiles::ReadFromDisc(const std::string& name, std::string& error) {
  const TreeArchive* found = m_main.Find(name) ? &m_main : nullptr;
  if (found == nullptr) {
    for (const TreeArchive& archive : Inner()) {
      if (archive.Find(name) != nullptr) {
        found = &archive;
        break;
      }
    }
  }
  auto data = found ? found->Read(*found->Find(name)) : std::nullopt;
  if (data)
    return ToGameCube(m_main.MadeFor(), name, std::move(*data), error);
  error = (found ? "This file on the disc is damaged: " : "There is no such file on the disc: ") + name;
  return std::nullopt;
}

} // namespace vexxed
