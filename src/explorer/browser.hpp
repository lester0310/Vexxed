// Selection and filtering do not depend on ImGui. Indices always refer to the original catalog.
#pragma once

#include "tools/catalog.hpp"

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace vexxed::explorer {

struct PlannedExport {
  std::size_t index = 0;
  std::string filename;
};

struct Browser {
  enum class Kind { All, Characters, Fixed, Levels };

  std::optional<Category> category;
  int world = 0;
  Kind kind = Kind::All;
  std::array<std::size_t, 9> counts{};
  std::array<std::size_t, 7> worlds{};
  std::array<std::size_t, 4> kinds{};
  std::vector<std::size_t> results;
  std::optional<std::size_t> selected;
  std::optional<std::size_t> anchor;
  std::set<std::size_t> marked;
  AnimationMatches clips;

  void Filter(const Catalog& catalog, const std::string& query);
  void Select(const Catalog& catalog, std::size_t index);
  void ToggleMarked(const Catalog& catalog, std::size_t index);
  void MarkRange(const Catalog& catalog, std::size_t toIndex);
  void MarkAllVisible(const Catalog& catalog);
  void ClearMarked();
  std::vector<std::size_t> MarkedItems(const Catalog& catalog) const;

  static Kind KindOf(const CatalogItem& item);
  static bool CanExport(const CatalogItem& item);
};

std::string DefaultExportName(const CatalogItem& item);
std::string EnsureGlbExtension(std::string path);
std::vector<PlannedExport> PlanBatchExport(const Catalog& catalog, const std::vector<std::size_t>& indices);

} // namespace vexxed::explorer
