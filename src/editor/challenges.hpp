// What happens to Vexx on his way: messages, places where he begins again, waves of enemies and races against the clock. Like the puzzles, each
// is a few objects with links.
#pragma once

#include "puzzles.hpp"

#include <string>
#include <vector>

namespace vexxed::editor {

struct Message {
  std::string text;
  float seconds = 5;
  bool isOnce = false; // else each time that he comes
  bool operator==(const Message&) const = default;
};
// A zone that shows a text when Vexx comes in
Key AddMessage(LevelDocument& document, const Message& message, const Vector& ground, unsigned gesture);
std::optional<Message> MessageOf(const TextNode& object); // of such a zone. Nothing: it is something else
void SetMessage(TextNode& object, const Message& message);

// After his death, Vexx begins at the last of these that he has been in, and looks where it looks.
Key AddCheckpoint(LevelDocument& document, const Vector& ground, float degrees, unsigned gesture);
bool IsCheckpoint(const TextNode& object);

struct Waves {
  std::vector<std::vector<Key>> waves{}; // enemies. Each wave appears when the one before is defeated
  bool startsInZone = true;              // the first one appears when Vexx comes into a new zone. Else it is there from the start
  Then then = Then::Appear;              // after the last one
  std::vector<Key> results{};          // of this; or none
};
// The new objects. Nothing: why it cannot be made is in `error`
std::optional<std::vector<Key>> MakeWaves(LevelDocument& document, const Waves& waves, const Vector& ground, const HeightOf& height, std::string& error, unsigned gesture);

struct Race {
  int rings = 5;             // new ones, in a line from the start
  std::vector<Key> pickups;  // instead of them: these must be taken in time
  float seconds = 30;
  Vector way{0, 0, -1};      // where the rings are, from the start
  Then then = Then::Appear;  // when he has done it
  std::vector<Key> results;
};
// The start is a zone. If the time is over, everything begins again, but pickups that he has stay his.
std::optional<std::vector<Key>> MakeRace(LevelDocument& document, const Race& race, const Vector& ground, std::string& error, unsigned gesture);

} // namespace vexxed::editor
