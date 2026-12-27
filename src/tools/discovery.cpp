#include "discovery.hpp"

#include "files/level.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <utility>

namespace vexxed {

using Bytes = std::vector<std::uint8_t>;

// Calls `visit` once for each different file inside the inner archives. Returns how many are damaged.
std::size_t VisitInnerFiles(GameFiles& files, const VisitFile& visit, const ReportDamage& report, std::stop_token stop) {
  std::size_t damaged = 0;
  std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
  for (const auto& archive : files.Inner()) {
    for (const auto& entry : archive.Entries()) {
      if (stop.stop_requested())
        return damaged;
      if (!seen.emplace(entry.nameCrc, entry.dataCrc).second)
        continue;
      std::string error;
      if (const auto data = files.ReadUnnamed(archive, entry, error)) {
        visit(*data);
      } else {
        ++damaged;
        if (report)
          report(error.empty() ? "damaged on the disc" : error);
      }
    }
  }
  return damaged;
}

// Lists the files with these endings. The names of files that exist only in the inner archives are not in the developers' list,
// but the files that describe the game's objects mention them.
std::set<std::string> FindNames(GameFiles& files, const std::vector<std::string>& endings, const ScanOptions& options) {
  std::set<std::string> names;
  const auto search = [&](const Bytes& data, std::string_view ending) {
    const auto same = [](std::uint8_t a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; };
    for (auto at = data.begin();; ++at) {
      at = std::search(at, data.end(), ending.begin(), ending.end(), same);
      if (at == data.end())
        break;
      auto start = at;
      while (start != data.begin() && at - start < 255 && *std::prev(start) >= ' ' && *std::prev(start) < 127)
        --start;
      const std::string name = CleanFileName(std::string(start, at) + std::string(ending));
      const std::size_t root = name.find("data\\");
      if (root != std::string::npos)
        names.insert(name.substr(root));
    }
  };
  const auto scan = [&](const Bytes& data) {
    for (const std::string& ending : endings)
      search(data, ending);
    if (options.type && data.size() >= 4 && data[0] == 1 && data[1] == 'a' && data[2] == 't' && data[3] == 'r')
      options.type(data);
  };
  VisitInnerFiles(files, scan, options.damaged, options.stop);
  for (const auto& [name, entry] : files.Names()) {
    if (options.stop.stop_requested())
      return {};
    if (name.ends_with(".atr")) {
      std::string message;
      if (const auto data = files.Read(name, message))
        scan(*data);
    }
    for (const std::string& ending : endings) {
      if (name.ends_with(ending))
        names.insert(name);
    }
  }
  std::erase_if(names, [&](const std::string& name) { return !files.Has(name); });
  return names;
}

std::vector<LevelInfo> ListLevels(GameFiles& files, const std::string& filter, std::stop_token stop) {
  std::vector<LevelInfo> levels;
  const auto read = [&](const std::string& file, std::string& error) { return files.Read(file, error); };
  for (const auto& [name, entry] : files.Names()) {
    if (stop.stop_requested())
      break;
    if (!name.starts_with("data\\levels\\") || !name.ends_with(".atr") || name.find(filter) == std::string::npos)
      continue;
    std::string error;
    const auto level = Level::Load(name, read, error);
    if (level) {
      levels.push_back({name, level->objects.size(), level->start.has_value(), {}});
      for (const auto& object : level->objects)
        levels.back().models.push_back(object.model);
    } else
      levels.push_back({name, 0, false, error.empty() ? "cannot load level" : error});
  }
  return levels;
}

} // namespace vexxed
