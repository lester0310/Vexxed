// The name of the world at the top right when a level begins: first for a moment in the letters of the Astarans, then in the usual ones.
//
// In the original, the links of autospawnadministrator.atr make a widget at the start of each level, AstaranLevelName.atr, whose links make a
// second one, LevelNames.atr. This is what those two do on the GameCube. See docs/notes/hud.md.
#pragma once

#include <vector>

namespace vexxed {

class LevelName {
public:
  static constexpr char kTexts[] = "data\\text\\zones.txm";
  // In kTexts, for the value 52 of game.hst; 0: nothing is written
  static int TextNumber(int world);

  struct Writing {
    bool isAstaran;
    float opacity, height; // 1: the usual one. The middle of it stays where it is.
  };
  // What is there this many seconds after the start of the level: none, one, or both for a moment
  static std::vector<Writing> At(float seconds);
};

} // namespace vexxed
