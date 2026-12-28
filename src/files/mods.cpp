#include "mods.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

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

constexpr char kOrder[] = "order.txt", kAbout[] = "mod.txt";

// The key and the value of a line of mod.txt. Both are empty for a comment.
std::pair<std::string, std::string> ReadLine(const std::string& line) {
  const std::string trimmed = Trim(line);
  const std::size_t space = trimmed.find_first_of(" \t");
  if (trimmed.empty() || trimmed.front() == '#' || space == std::string::npos)
    return {};
  return {Lower(trimmed.substr(0, space)), Trim(trimmed.substr(space + 1))};
}

// Without the mark that some editors put at the beginning
std::vector<std::string> ReadLines(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<std::string> lines;
  for (std::string line; std::getline(in, line);) {
    if (lines.empty() && line.starts_with("\xEF\xBB\xBF"))
      line.erase(0, 3);
    if (line.ends_with('\r'))
      line.pop_back();
    lines.push_back(line);
  }
  return lines;
}

// The old file stays if the new one cannot be written completely.
bool WriteLines(const std::filesystem::path& path, const std::vector<std::string>& lines, std::string& error) {
  std::filesystem::path other = path;
  other += ".new";
  std::error_code problem;
  {
    std::ofstream out(other, std::ios::binary);
    for (const std::string& line : lines)
      out << line << '\n';
    out.close();
    if (!out)
      problem = std::make_error_code(std::errc::io_error);
  }
  if (!problem)
    std::filesystem::rename(other, path, problem);
  if (!problem)
    return true;
  std::error_code ignored;
  std::filesystem::remove(other, ignored);
  error = "cannot write " + PathToText(path);
  return false;
}

} // namespace

std::string PathToText(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

std::filesystem::path TextToPath(std::string_view text) { return std::u8string(text.begin(), text.end()); }

ModInfo ReadModInfo(const std::filesystem::path& root) {
  ModInfo info;
  info.root = root;
  info.name = PathToText(root.filename());
  for (const std::string& line : ReadLines(root / kAbout)) {
    const auto [key, value] = ReadLine(line);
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

std::vector<ModInfo> ListMods(const std::filesystem::path& modsDir) {
  std::vector<ModInfo> mods;
  std::error_code error;
  if (modsDir.empty() || !std::filesystem::is_directory(modsDir, error))
    return mods;
  std::vector<std::filesystem::path> entries;
  for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(modsDir, error)) {
    std::error_code entryError;
    if (entry.is_directory(entryError) && !PathToText(entry.path().filename()).starts_with('.'))
      entries.push_back(entry.path());
  }
  std::sort(entries.begin(), entries.end());
  const std::vector<std::string> order = ReadLines(modsDir / kOrder);
  // Its line. The weakest are at the end of the file, and those that are not in it are the strongest.
  const auto lineOf = [&](const std::filesystem::path& path) { return std::find(order.begin(), order.end(), PathToText(path.filename())) - order.begin(); };
  std::stable_sort(entries.begin(), entries.end(), [&](const auto& a, const auto& b) {
    const auto first = lineOf(a), second = lineOf(b), none = static_cast<std::ptrdiff_t>(order.size());
    return first == none || second == none ? first != none && second == none : first > second;
  });
  for (const std::filesystem::path& path : entries)
    mods.push_back(ReadModInfo(path));
  return mods;
}

std::vector<ModInfo> DiscoverMods(const std::filesystem::path& modsDir) {
  std::vector<ModInfo> mods = ListMods(modsDir);
  std::erase_if(mods, [](const ModInfo& mod) { return !mod.enabled; });
  return mods;
}

bool SetModEnabled(ModInfo& mod, bool enabled, std::string& error) {
  std::vector<std::string> lines = ReadLines(mod.root / kAbout);
  std::erase_if(lines, [](const std::string& line) { return ReadLine(line).first == "enabled"; });
  lines.push_back(enabled ? "enabled true" : "enabled false");
  if (!WriteLines(mod.root / kAbout, lines, error))
    return false;
  mod.enabled = enabled;
  return true;
}

bool SaveModOrder(const std::filesystem::path& modsDir, const std::vector<ModInfo>& mods, std::string& error) {
  std::vector<std::string> lines{"# The strongest mod comes first. The Mods menu of the game writes this file."};
  for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod)
    lines.push_back(PathToText(mod->root.filename()));
  return WriteLines(modsDir / kOrder, lines, error);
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
