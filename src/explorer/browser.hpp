// Selection and filtering do not depend on ImGui. Indices always refer to the original catalog.
#pragma once

#include "tools/catalog.hpp"

#include <array>
#include <optional>

namespace vexxed::explorer {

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
  AnimationMatches clips;

  void Filter(const Catalog& catalog, const std::string& query);
  void Select(const Catalog& catalog, std::size_t index);
  static Kind KindOf(const CatalogItem& item);
};

std::string DefaultExportName(const CatalogItem& item);
std::string EnsureGlbExtension(std::string path);

} // namespace vexxed::explorer
