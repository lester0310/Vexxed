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

} // namespace vexxed::explorer
