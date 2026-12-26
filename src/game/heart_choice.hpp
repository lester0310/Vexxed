// The nine worlds and their hearts, as the menus count them that let the player choose one: the menu of the hub (HUB_HeartSelect) and
// the inventory. What these menus do is in heart_choice.cpp: the event "jscase" with the numbers 0, 3, 4 and 7 to 9.
//
// The hearts are items of hearts.hst, all in one row: 1 to 10 are those of the first world. The rules and the tables follow
// CSpecialCaseLinkEvent in GameEvents.cpp and CJinxedGame in JinxedGame.cpp of Vexx Decompiled. See docs/notes/hub.md.
#pragma once

#include <utility>

namespace vexxed::hearts {

constexpr int kWorlds = 9, kMostInWorld = 10;
constexpr char kFile[] = "data\\history\\hearts.hst";
constexpr char kWorldsSeenFile[] = "data\\history\\inventory.hst"; // items 1 to 9: Vexx has been there

// Worlds and hearts count from 1.
int CountIn(int world);
int NumberOf(int world, int heart); // its item in hearts.hst

// The text that tells where a heart is
struct Hint {
  bool isInAddendum = false; // else in HeartHints.txm
  int number = 0;
};
Hint HintFor(int number);

// Both count from 0 here, as the counters of the menus do. Beyond the last world comes the first, and the same for the hearts.
std::pair<int, int> GoAround(int world, int heart);

} // namespace vexxed::hearts
