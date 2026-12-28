// Finds the music of a level. The game has no list of it: the levels start their music with the links of their objects,
// like everything that happens in them (link_cause.cpp and link_events_front.cpp of Vexx Decompiled). There are two ways:
//
// 1. Most levels have a link with the cause "Level." and an event "Play sound".
// 2. The nine big levels outside set item 109 of data\History\Game.hst to a number from 1 to 9 instead. The object
//    autospawnadministrator.atr has two links for each number: one for the day and one for the night.
//
// The meaning of the numbers in the links was read from how the levels use them, not from the code.
#pragma once

#include "level.hpp"
#include "sound.hpp"

#include <functional>
#include <optional>
#include <string>

namespace vexxed {

using ReadSoundInfo = std::function<std::optional<SoundInfo>(int number)>;

// The music that a level starts: an optional non-looping introduction followed by its looping track.
struct LevelMusic {
  int intro = 0; // non-looping introduction (plays > 0), or 0 if none
  int loop = 0;  // repeating track (plays == 0), or 0 if none

  bool IsEmpty() const { return intro == 0 && loop == 0; }
};

// Returns both the optional introduction and the repeating music track of the level.
LevelMusic FindLevelMusicTrack(const std::string& name, const Level::ReadFile& read, const ReadSoundInfo& readInfo, bool isNight);

// Returns the number of the sound, or nothing if the level does not start music by itself, or it cannot be read.
// `name`: the level's .atr file
std::optional<int> FindLevelMusic(const std::string& name, const Level::ReadFile& read, const ReadSoundInfo& readInfo, bool isNight);

} // namespace vexxed
