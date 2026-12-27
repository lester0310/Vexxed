// Disc queries shared by vexxed-files and the explorer.
#pragma once

#include "files/game_files.hpp"

#include <functional>
#include <set>
#include <stop_token>
#include <string>
#include <vector>

namespace vexxed {

using VisitFile = std::function<void(const std::vector<std::uint8_t>&)>;

using ReportDamage = std::function<void(const std::string&)>;

struct ScanOptions {
  ReportDamage damaged;
  VisitFile type; // object types (.atr) found while looking for names
  std::stop_token stop;
};

std::size_t VisitInnerFiles(GameFiles& files, const VisitFile& visit, const ReportDamage& damaged, std::stop_token stop = {});
std::set<std::string> FindNames(GameFiles& files, const std::vector<std::string>& endings, const ScanOptions& options = {});

struct LevelInfo {
  std::string name;
  std::size_t objects = 0;
  bool hasStart = false;
  std::string error; // empty for a readable level
  std::vector<std::string> models{}; // one per visible object, including repeated models
};
std::vector<LevelInfo> ListLevels(GameFiles& files, const std::string& filter, std::stop_token stop = {});

} // namespace vexxed
