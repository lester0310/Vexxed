// Worlds that players have made: new levels in mods, which no level of the game leads to. The Worlds page of the menu lists them, and each
// has a saved game of its own, see menu/saved_games.hpp.
//
// A world is data\levels\custom\NAME\NAME.atr. In its variables, VEXXED_TITLE is the name that players see.
#pragma once

#include "game_files.hpp"

#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct CustomWorld {
  std::string level; // its .atr file
  std::string title, author, description; // UTF-8. The last two are those of the mod.
  std::set<int> hearts; // that Vexx can get in it: numbers of hearts.hst
};

constexpr std::string_view kCustomLevels = "data\\levels\\custom\\";
constexpr char kTitleVariable[] = "VEXXED_TITLE";
// The one for 100 shards. The links of the game choose it, because a custom world says that it is the first world.
constexpr int kShardHeart = 10, kShardsForHeart = 100;

bool IsCustomWorld(std::string_view level);
std::string CustomWorldKey(const std::string& level); // NAME
std::string WorldPictureName(const std::string& level); // a .png file (or a .jpg with this name) for the menu, which can be missing
// Whether a way between these levels leaves a custom world or comes into one. Each has saved values of its own.
bool LeavesWorld(const std::string& from, const std::string& to);

// Those of all mods in `files`, by their titles. Where two mods have a world with the same name, the stronger one counts.
std::vector<CustomWorld> FindCustomWorlds(GameFiles& files);
CustomWorld ReadCustomWorld(GameFiles& files, const std::string& level);

} // namespace vexxed
