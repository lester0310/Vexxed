// Disc queries shared by vexxed-files and the explorer.
#pragma once

#include "files/game_files.hpp"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace vexxed {

using VisitFile = std::function<void(const std::vector<std::uint8_t>&)>;

std::size_t VisitInnerFiles(GameFiles& files, const VisitFile& visit);
std::set<std::string> FindNames(GameFiles& files, const std::vector<std::string>& endings);
int ListLevels(GameFiles& files, const std::string& filter);

} // namespace vexxed
