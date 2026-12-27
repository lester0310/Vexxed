#include "discovery.hpp"

#include "files/level.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string_view>
#include <utility>

namespace vexxed {

using Bytes = std::vector<std::uint8_t>;

// Calls `visit` once for each different file inside the inner archives. Returns how many are damaged.
std::size_t VisitInnerFiles(GameFiles& files, const VisitFile& visit) {
  std::size_t damaged = 0;
  std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
  for (const auto& archive : files.Inner()) {
    for (const auto& entry : archive.Entries()) {
      if (!seen.emplace(entry.nameCrc, entry.dataCrc).second)
        continue;
      std::string error;
      if (const auto data = files.ReadUnnamed(archive, entry, error)) {
        visit(*data);
      } else {
        ++damaged;
        std::fprintf(stderr, "a file of an inner archive: %s\n", error.empty() ? "damaged on the disc" : error.c_str());
      }
    }
  }
  return damaged;
}

// Lists the files with these endings. The names of files that exist only in the inner archives are not in the developers' list,
// but the files that describe the game's objects mention them.
std::set<std::string> FindNames(GameFiles& files, const std::vector<std::string>& endings) {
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
  VisitInnerFiles(files, [&](const Bytes& data) {
    for (const std::string& ending : endings)
      search(data, ending);
  });
  for (const auto& [name, entry] : files.Names()) {
    std::string message;
    const auto data = name.ends_with(".atr") ? files.Read(name, message) : std::nullopt;
    for (const std::string& ending : endings) {
      if (data)
        search(*data, ending);
    }
  }
  for (const auto& [name, entry] : files.Names()) {
    for (const std::string& ending : endings) {
      if (name.ends_with(ending))
        names.insert(name);
    }
  }
  std::erase_if(names, [&](const std::string& name) { return !files.Has(name); });
  return names;
}

// Lists the levels that can be read, and what is in them.
int ListLevels(GameFiles& files, const std::string& filter) {
  std::size_t count = 0;
  for (const auto& [name, entry] : files.Names()) {
    if (!name.starts_with("data\\levels\\") || !name.ends_with(".atr") || name.find(filter) == std::string::npos)
      continue;
    const auto read = [&](const std::string& file, std::string& error) { return files.Read(file, error); };
    std::string error;
    const auto level = Level::Load(name, read, error);
    if (level)
      std::printf("%5zu objects%s  %s\n", level->objects.size(), level->start ? ", start" : "       ", name.c_str());
    else
      std::fprintf(stderr, "%s cannot be read: %s\n", name.c_str(), error.c_str());
    count += level ? 1 : 0;
  }
  std::fprintf(stderr, "%zu levels. The ones with a start can be shown with --inside.\n", count);
  return 0;
}

} // namespace vexxed
