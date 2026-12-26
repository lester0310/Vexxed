// The fog of a level: how it is set, and what the graphics chip gets of it.
//
// The object of the kind "Deity" holds it, in the settings of its type and then its own:
//   F_F  bits; without the first one there is no fog      F_T  how thick it is, from 0 to 1
//   F_BD, F_ED  where it begins and ends, in meters       F_C  its colour: red is the lowest byte
// Links change it while the game runs, through the channels 32 to 38: with the time of day, or when Vexx is under water.
// The rules follow Fog.cpp, ps2_fog_manager.cpp and engine_states.cpp of Vexx Decompiled. See docs/notes/fog.md.
#pragma once

#include "files/compiled_text.hpp"

#include <array>
#include <cstdint>

namespace vexxed {

struct LevelFog {
  static constexpr std::uint32_t kIsOn = 1;

  std::uint32_t flags = 0;
  float thickness = 1, nearest = 0, farthest = 100;
  std::array<float, 3> color{1, 1, 1}; // from 0 to 1

  void Apply(const TextPart& settings);
  bool IsOn() const { return (flags & kIsOn) != 0; }

  // CMachinePartFormula::OutputChannelType
  static bool IsChannel(int channel) { return channel >= kThickness && channel <= kGray; }
  float Get(int channel) const;
  void Set(int channel, float value);

  // The colour that something has at this distance is that of the fog times Strength, plus its own times the rest.
  struct Range {
    float start = 0, end = 0;
    float Strength(float distance) const;
  };
  Range ForChip() const;
  std::array<std::uint8_t, 3> Bytes() const; // the colour

private:
  enum : int { kThickness = 32, kNearest, kFarthest, kRed, kGreen, kBlue, kGray };
};

} // namespace vexxed
