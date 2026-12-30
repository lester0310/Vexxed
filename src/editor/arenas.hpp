// The fights with bosses, with everything that belongs to them. In the levels of the game, a boss is one object, and his ring, cameras, the
// board with the score and the heart are others that are linked to him. All of them are copied together, from the player's own disc.
#pragma once

#include "level_document.hpp"

#include <string>
#include <vector>

namespace vexxed::editor {

struct Arena {
  const char *name, *help;
  const char* level;                   // of the game, where it is
  const char* boss;                    // its type
  const char* ring;                    // the name of the object in the middle of the ring
  float floor;                         // the height of the ring's floor in that level
  float width;                         // meters
  std::vector<std::string> also, skip; // names or parts of types: what belongs to it without a link, and what does not belong to it
  bool hasGround;                      // its ring is made of objects
};
const std::vector<Arena>& Arenas();

struct ArenaChoice {
  Vector ground{};        // the middle of the ring
  bool hasPlatform = true; // a round platform as the ring, for ground without one. Else who leaves the ring on flat ground has lost, too
};
// The copies, the boss first. `from`: the level of the arena. Nothing, and a message in `error`, if that has no such boss
std::vector<Key> AddArena(LevelDocument& document, const LevelDocument& from, const Arena& arena, const ArenaChoice& choice, std::string& error, unsigned gesture);
// Whether the level has its boss already. The game knows only one ring by its name.
bool HasArena(const LevelDocument& document, const Arena& arena);
// All that belongs to the fight and has a place in the level, the boss first. Nothing if it has another boss, or none.
// `withScreen`: also what is on the screen, such as the score. That must not be moved.
std::vector<Key> ArenaIn(const LevelDocument& document, const Arena& arena, bool withScreen = false);

} // namespace vexxed::editor
