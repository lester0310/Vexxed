#include "mods.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace vexxed {
namespace {

std::string Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r'))
    text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r'))
    text.remove_suffix(1);
  return std::string(text);
}

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& ch : out)
    if (ch >= 'A' && ch <= 'Z')
      ch = static_cast<char>(ch - 'A' + 'a');
  return out;
}

} // namespace

ModInfo ReadModInfo(const std::filesystem::path& root) {
  ModInfo info;
  info.root = root;
  info.name = root.filename().string();
  const std::filesystem::path manifest = root / "mod.txt";
  std::ifstream in(manifest, std::ios::binary);
  if (!in)
    return info;
  std::string line;
  while (std::getline(in, line)) {
    const std::string trimmed = Trim(line);
    if (trimmed.empty() || trimmed.front() == '#')
      continue;
    const std::size_t space = trimmed.find_first_of(" \t");
    if (space == std::string::npos)
      continue;
    const std::string key = Lower(trimmed.substr(0, space));
    const std::string value = Trim(trimmed.substr(space + 1));
    if (key == "name" && !value.empty())
      info.name = value;
    else if (key == "author")
      info.author = value;
    else if (key == "description")
      info.description = value;
    else if (key == "enabled") {
      const std::string low = Lower(value);
      info.enabled = low != "0" && low != "false" && low != "no" && low != "off";
    }
  }
  return info;
}

std::vector<ModInfo> DiscoverMods(const std::filesystem::path& modsDir) {
  std::vector<ModInfo> mods;
  std::error_code error;
  if (modsDir.empty() || !std::filesystem::is_directory(modsDir, error))
    return mods;
  std::vector<std::filesystem::path> entries;
  for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(modsDir, error)) {
    std::error_code entryError;
    if (entry.is_directory(entryError))
      entries.push_back(entry.path());
  }
  std::sort(entries.begin(), entries.end());
  for (const std::filesystem::path& path : entries) {
    ModInfo info = ReadModInfo(path);
    if (info.enabled)
      mods.push_back(std::move(info));
  }
  return mods;
}

std::optional<std::filesystem::path> ResolveModPath(const std::filesystem::path& root, std::string_view gamePath) {
  const std::string clean = CleanFileName(gamePath);
  if (clean.empty() || clean.front() == '\\' || clean.find(':') != std::string::npos)
    return std::nullopt;
  std::filesystem::path resolved = root;
  std::size_t start = 0;
  while (start < clean.size()) {
    const std::size_t end = clean.find('\\', start);
    const std::string_view part = std::string_view(clean).substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
    if (part.empty() || part == "." || part == "..")
      return std::nullopt;
    resolved /= part;
    if (end == std::string_view::npos)
      break;
    start = end + 1;
  }
  return resolved;
}

} // namespace vexxed
