#include "browser.hpp"

#include <algorithm>

namespace vexxed::explorer {

Browser::Kind Browser::KindOf(const CatalogItem& item) {
  if (item.name.ends_with(".atr"))
    return Kind::Levels;
  return item.name.ends_with(".atf") ? Kind::Characters : Kind::Fixed;
}

void Browser::Select(const Catalog& catalog, std::size_t index) {
  selected = index;
  clips = catalog.AnimationsFor(catalog.items[index]);
}

void Browser::Filter(const Catalog& catalog, const std::string& query) {
  counts = {};
  worlds = {};
  kinds = {};
  results.clear();
  for (std::size_t i = 0; i < catalog.items.size(); ++i) {
    const auto& item = catalog.items[i];
    if (!item.Matches(query))
      continue;
    ++counts[static_cast<std::size_t>(item.category)];
    ++worlds[item.world];
    if ((category && *category != item.category) || (world && world != item.world))
      continue;
    const auto type = KindOf(item);
    ++kinds[0];
    ++kinds[static_cast<std::size_t>(type)];
    if (kind == Kind::All || type == kind)
      results.push_back(i);
  }
  std::stable_sort(results.begin(), results.end(), [&](auto a, auto b) {
    const auto& left = catalog.items[a];
    const auto& right = catalog.items[b];
    if (left.category != right.category)
      return left.category < right.category;
    if (left.world != right.world)
      return left.world < right.world;
    if (left.label != right.label)
      return left.label < right.label;
    return left.name < right.name;
  });
  if (results.empty()) {
    selected.reset();
    clips = {};
  } else if (!selected || std::find(results.begin(), results.end(), *selected) == results.end()) {
    Select(catalog, results.front());
  }
}

std::string DefaultExportName(const CatalogItem& item) {
  std::string base = item.label;
  if (base.empty()) {
    base = item.name;
    const auto slash = base.find_last_of("/\\");
    if (slash != std::string::npos)
      base = base.substr(slash + 1);
  }
  for (const auto* ext : {".atf", ".mtf", ".atr", ".ATF", ".MTF", ".ATR"}) {
    if (base.ends_with(ext)) {
      base.resize(base.size() - 4);
      break;
    }
  }
  for (char& ch : base) {
    if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
      ch = '_';
  }
  while (!base.empty() && (base.front() == ' ' || base.front() == '.'))
    base.erase(base.begin());
  while (!base.empty() && (base.back() == ' ' || base.back() == '.'))
    base.pop_back();
  if (base.empty())
    base = "export";
  return base + ".glb";
}

std::string EnsureGlbExtension(std::string path) {
  if (path.size() >= 4) {
    const auto tail = path.substr(path.size() - 4);
    if (tail == ".glb" || tail == ".GLB" || tail == ".Glb")
      return path;
  }
  return path + ".glb";
}

} // namespace vexxed::explorer
