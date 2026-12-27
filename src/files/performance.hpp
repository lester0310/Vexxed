// Reader for the game's performances (.pg): recordings of a character that walks, which a level plays again.
//
// A compiled text file without the four bytes in front, see compiled_text.hpp. Each part PERFORMANCE has the name of the object that moves, START the
// seconds before it begins, SAMPLE those between two moments, METERS and DEGREES the steps of the stream, and STREAM the moments: a byte with flags for
// what has changed, a second one if the lowest bit says so, and then the changes in steps, or the new values themselves.
// The rules follow Performance.cpp and PerformanceGroups.cpp of Vexx Decompiled.
#pragma once

#include "vector.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Performance {
  struct Moment {
    Vector position{}; // of his middle
    float yaw = 0;     // radians
    int mode = 0;      // what he does, by its number in the original
  };
  std::string performer;
  float start = 0, sample = 0.0333f, rate = 1; // seconds; how fast
  std::vector<Moment> moments; // at least one

  float Length() const { return start + static_cast<float>(moments.size() - 1) * sample / rate; }
  // `seconds` since it was started. Between two moments, he is already doing what he does in the second one.
  Moment At(float seconds) const;

  // Of the first performance in the file; the game uses no file with several.
  // Returns nothing, and a message in `error`, if the data is not valid.
  static std::optional<Performance> Parse(std::vector<std::uint8_t> file, std::string& error);
};

} // namespace vexxed
