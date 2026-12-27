// Selection and filtering do not depend on ImGui. Indices always refer to the original catalog.
#pragma once

#include "files/console.hpp"
#include "tools/catalog.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace vexxed::explorer {

struct DiscMetadata {
  Console console = Console::GameCube;
  std::string badge;       // e.g. "GameCube EU", "Xbox ROM", "PS2 Proto"
  std::string platform;    // "GameCube", "PlayStation 2", "Xbox"
  std::string region;      // "Europe", "North America", "Early / Prototype", ...
  std::string code;        // e.g. "GJXP51", "SLES_504.81", "XXXX_123.45"
  std::string source;      // "Disc image" or "Game folder"
  std::string description; // full human-readable description
  std::uint64_t sizeBytes = 0;
  std::size_t archiveFiles = 0;
  std::size_t namedFiles = 0;

  static DiscMetadata Build(Console console, const std::string& description, bool isFolder,
                            std::uint64_t sizeBytes, std::size_t archiveFiles, std::size_t namedFiles);
};

std::string FormatSize(std::uint64_t bytes);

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
