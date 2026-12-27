// Layout of the supported European GameCube disc. See docs/notes/game-folder.md.
#pragma once

#include "files/game_disc.hpp"

#include <array>
#include <string_view>

namespace vexxed::installer {

inline constexpr std::string_view kDiscSha1 = "35f69444fd214b865752a7f8fa7dd351f24fc773";
struct File {
  const char* path;
  std::uint32_t size;
  const char* sha1; // null for the archive, which is checked entry by entry
};
inline constexpr File kArchive{GameDisc::kArchive, 740577544, nullptr};
inline constexpr std::array<File, 5> kMovies{{
    {"Data/Videos/Open-p.thp", 24913760, "c31076fc2db580c18c47d76d42590b54d5b2472b"},
    {"Data/Videos/Attr-g-p.thp", 42745536, "37d5553f2d254dd0ee32636a869e2188b7cc3ba1"},
    {"Data/Videos/Cine1-ep.thp", 147872128, "f37e761c693f3218bea3355daa035250d985f4dc"},
    {"Data/Videos/Cine2-ep.thp", 95433728, "f892340ab2738801b0d0e511fce4f903227c5b2a"},
    {"Data/Videos/Cine3-ep.thp", 110793792, "f68b36f439dcfef33396ea440edb295ac406fb4e"}
}};
inline constexpr std::uint64_t kTotal = [] {
  std::uint64_t size = kArchive.size;
  for (const auto& movie : kMovies)
    size += movie.size;
  return size;
}();
static_assert(kTotal == 1162336488);

// Cross-check the table against the verified disc. A corrupted table must
// never be able to move or shorten the region we skip.
inline constexpr std::uint32_t kTableSize = 4 + 16 * 4217;
inline constexpr std::uint32_t kSkip = 401091;
inline constexpr std::uint32_t kSkipSize = 123628;
std::vector<TreeArchive::Entry> ReadTable(const std::vector<std::uint8_t>& table);

} // namespace vexxed::installer
