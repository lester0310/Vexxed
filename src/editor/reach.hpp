// Where Vexx can go in a level: places that he cannot leave again, and things that he cannot reach.
//
// It is an estimate. The ground is looked at in columns, and he goes from one to the next if his best jump is high and far enough. It is
// generous: what it finds is almost always a mistake in the level, but it does not find everything.
#pragma once

#include "level_document.hpp"
#include "placing.hpp"

#include <cstddef>
#include <vector>

namespace vexxed::editor {

inline constexpr float kHighestJump = 4.3f, kFarthestJump = 7.8f; // meters, see View::DrawGuide

struct GroundFace {
  std::array<Vector, 3> corners;
  bool bothSides = false;
  bool blocks = true; // else he can stand on it, but it stops nobody: it may be gone, or have no collision
};
// Something that takes him along: he can get on near each of these places and off near all others. A platform with a path, a wall to climb, water
struct Carrier {
  std::vector<Vector> places;
  float reach = 3;            // to the side, meters
  float under = kHighestJump; // he can get on from so far below a place,
  float above = kHighestJump; // and gets off so far above it. Down is always possible
};
struct Terrain {
  std::vector<GroundFace> faces;
  std::vector<Carrier> carriers;
  std::vector<Box> deadly; // he dies in these boxes
  float lowest = -1e9f;        // and below this height
  Vector start{};              // his feet
  std::vector<std::pair<Key, Vector>> wanted; // what he should be able to reach
};

struct Reach {
  struct Trap {
    Vector middle{};
    float area = 0; // square meters
    std::vector<Vector> places; // all of it, one for each column
  };
  std::vector<Trap> traps; // he gets there, but not back to the start. The largest one first
  std::vector<Key> unreached;
  float width = 1;      // of a column
  bool hasStart = true; // false: there is no ground under the start, so nothing else is known
};
Reach FindReach(const Terrain& terrain);

} // namespace vexxed::editor
