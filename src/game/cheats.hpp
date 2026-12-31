// Optional cheat switches for the port, based on debug flags left in the original GameCube binary
// (see docs/notes/cheats-and-debug-modes.md). Always off at startup and never saved to disk.
#pragma once

#include <string>

namespace vexxed {

struct Cheats {
  bool godMode = false;            // m_bPlayerIsInvincible: only falls, crushing and quicksand hurt him
  bool flyMode = false;            // unlocks Fly mode: L+R, N, or a button on a touchscreen
  bool flyNow = false;             // he flies now
  bool brainDeadCreatures = false; // m_AllCreaturesAreBrainDead: creatures do not think or walk
  bool infinitePower = false;      // keeps talon/claw power charged at maximum
  bool movieModel = false;         // Vexx looks as in the movies, see scene/vexx_looks.hpp. Not a cheat, but it is kept like them
  std::string currentLevel{};      // the one Vexx is in, where the level select begins
  std::string warpLevel{};         // one-shot level select request from the Cheats tab; cleared once consumed

  bool operator==(const Cheats&) const = default;
};

} // namespace vexxed
