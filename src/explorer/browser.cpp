#include "browser.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace vexxed::explorer {

Browser::Kind Browser::KindOf(const CatalogItem& item) {
  if (item.name.ends_with(".atr"))
    return Kind::Levels;
  return item.name.ends_with(".atf") ? Kind::Characters : Kind::Fixed;
}

bool Browser::CanExport(const CatalogItem& item) {
  return item.error.empty() && (KindOf(item) == Kind::Levels || item.triangles > 0);
}

void Browser::Select(const Catalog& catalog, std::size_t index) {
  selected = index;
  anchor = index;
  clips = catalog.AnimationsFor(catalog.items[index]);
}

void Browser::ToggleMarked(const Catalog& catalog, std::size_t index) {
  if (index >= catalog.items.size() || !CanExport(catalog.items[index]))
    return;
  if (marked.contains(index))
    marked.erase(index);
  else
    marked.insert(index);
  anchor = index;
}

void Browser::MarkRange(const Catalog& catalog, std::size_t toIndex) {
  const auto endIt = std::find(results.begin(), results.end(), toIndex);
  if (endIt == results.end())
    return;
  const auto startIt = anchor ? std::find(results.begin(), results.end(), *anchor) : endIt;
  const auto first = startIt == results.end() ? endIt : std::min(startIt, endIt);
  const auto last = startIt == results.end() ? endIt : std::max(startIt, endIt);
  for (auto it = first; it <= last; ++it) {
    if (CanExport(catalog.items[*it]))
      marked.insert(*it);
  }
}

void Browser::MarkAllVisible(const Catalog& catalog) {
  for (const auto index : results) {
    if (CanExport(catalog.items[index]))
      marked.insert(index);
  }
}

void Browser::ClearMarked() { marked.clear(); }

std::vector<std::size_t> Browser::MarkedItems(const Catalog& catalog) const {
  std::vector<std::size_t> out;
  out.reserve(marked.size());
  for (const auto index : marked) {
    if (index < catalog.items.size() && CanExport(catalog.items[index]))
      out.push_back(index);
  }
  return out;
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

std::vector<PlannedExport> PlanBatchExport(const Catalog& catalog, const std::vector<std::size_t>& indices) {
  std::vector<PlannedExport> plan;
  plan.reserve(indices.size());
  std::set<std::string> usedLower;
  const auto lower = [](std::string s) {
    for (char& ch : s)
      ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
  };
  for (const auto index : indices) {
    if (index >= catalog.items.size())
      continue;
    std::string candidate = DefaultExportName(catalog.items[index]);
    const std::string stem = candidate.substr(0, candidate.size() - 4);
    for (std::size_t suffix = 2; !usedLower.insert(lower(candidate)).second; ++suffix)
      candidate = stem + "_" + std::to_string(suffix) + ".glb";
    plan.push_back({index, std::move(candidate)});
  }
  return plan;
}

} // namespace vexxed::explorer
