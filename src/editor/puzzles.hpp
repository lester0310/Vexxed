// Puzzles that are made of two choices: when it happens, and what happens then. The links for both are made here.
#pragma once

#include "zones.hpp"

namespace vexxed::editor {

enum class When { Button, Zone, Defeated, Collected };
enum class Then { Open, Appear, Disappear, Go };
struct ChoiceInfo {
  const char *name, *help;
};
const ChoiceInfo& InfoOf(When when);
const ChoiceInfo& InfoOf(Then then);
inline constexpr std::size_t kWhens = 4, kThens = 4;

struct Puzzle {
  When when = When::Button;
  std::vector<Key> causes; // the enemies or pickups; of a button or a zone, an old one. None: a new one is made
  int count = 0;           // so many of them are enough; 0: all
  Then then = Then::Open;
  std::vector<Key> results; // what opens, appears, disappears or starts on its path
  Vector move{0, 3, 0};     // meters, for Open
  float seconds = 1;        // that it takes to open
  float back = 0;           // after so many seconds everything is as before, and it can be done again; 0: it stays
};

// Only what happens then: gets the results ready, and returns the events for a link of another object
std::vector<TextNode> PrepareResults(LevelDocument& document, const Puzzle& puzzle, unsigned gesture);

// Nothing: why it cannot be made is in `error`. Else the new objects, or the ones that were changed if there are none
std::optional<std::vector<Key>> MakePuzzle(LevelDocument& document, const Puzzle& puzzle, const Vector& ground, const HeightOf& height, std::string& error, unsigned gesture);

} // namespace vexxed::editor
