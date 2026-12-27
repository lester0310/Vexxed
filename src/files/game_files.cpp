#include "game_files.hpp"

#include "mods.hpp"

#include <fstream>
#include <iterator>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

std::map<std::string, TreeArchive::Entry> ReadNames(const TreeArchive& archive) {
  std::map<std::string, TreeArchive::Entry> names;
  const TreeArchive::Entry* list = archive.Find("tempfiles.txt");
  const auto text = list ? archive.Read(*list) : std::nullopt;
  if (!text)
    return names;
  std::string line;
  const auto add = [&] {
    // Lines look like C:\VexxDataGC_TreFiles\Data\...; the game's own names start after the second backslash.
    const std::size_t drive = line.find('\\');
    const std::size_t root = drive == std::string::npos ? drive : line.find('\\', drive + 1);
    if (root != std::string::npos) {
      const std::string name = CleanFileName(line.substr(root + 1));
      if (const TreeArchive::Entry* entry = archive.Find(name))
        names.emplace(name, *entry);
    }
    line.clear();
  };
  for (const std::uint8_t letter : *text) {
    if (letter == '\n')
      add();
    else if (letter != '\r')
      line += static_cast<char>(letter);
  }
  add();
  return names;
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

std::optional<std::vector<std::uint8_t>> GameFiles::Read(const std::string& name, std::string& error) {
  for (auto it = m_modFolders.rbegin(); it != m_modFolders.rend(); ++it) {
    if (const auto path = ResolveModPath(*it, name)) {
      std::error_code ec;
      if (std::filesystem::is_regular_file(*path, ec)) {
        std::ifstream in(*path, std::ios::binary);
        if (!in) {
          error = "This mod file cannot be read: " + path->string();
          return std::nullopt;
        }
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
      }
    }
  }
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
  if (!data)
    error = (found ? "This file on the disc is damaged: " : "There is no such file on the disc: ") + name;
  return data;
}

} // namespace vexxed
