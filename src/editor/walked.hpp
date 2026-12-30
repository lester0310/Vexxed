// Where Vexx has been in the last test, from the file that the game writes for that (app/walked_way.hpp).
#pragma once

#include "files/vector.hpp"

#include <string>
#include <vector>

namespace vexxed::editor {

struct WalkedStep {
  Vector place{}; // his feet
  enum class Kind { Ground, Air, Death } kind = Kind::Ground;
  bool isFirst = false; // of a new try: no line leads to it
};
// Only what he did in this level
std::vector<WalkedStep> ReadWalked(const std::string& text, const std::string& level);

} // namespace vexxed::editor
