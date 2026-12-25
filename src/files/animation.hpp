// Reader for the game's animations (.anm): how the bones of a character move.
//
// The container is that of part_file.hpp. The parts used here, inside ANIM:
//   HDR   s32 number of bones, f32 length (the game calculates it again), s32 number of frames,
//         s32 frames per second, s32 format: 1, packed, in every animation of the game
//   DOF   3 bits for each bone; the third says that the bone also moves, and not only turns
//   STRM  s16 frames in a block, s16 number of blocks, f32 size of one step of a turn, f32 size of one
//         step of a move, s32 size, the blocks
//   BKBY  s32 count, then the start of each block and the end of the last, s32
// These numbers are big-endian. The blocks are bits, lowest first, see animation.cpp.
// The rules follow skeleton.cpp and skeleton_stream.cpp of Vexx Decompiled.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Animation {
  struct Key {
    std::array<float, 4> turn{0, 0, 0, 1}; // x, y, z, w; relative to the parent
    std::array<float, 3> move{};           // added to the bone's offset from its parent
  };

  std::size_t bones = 0;
  std::size_t frames = 0;
  int framesPerSecond = 0;
  std::vector<Key> keys; // all bones of the first frame, then those of the second, and so on

  // In seconds. The last frame is the same moment as the first one of the next round.
  float Length() const { return static_cast<float>(frames - 1) / static_cast<float>(framesPerSecond); }

  static bool IsAnimation(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid animation.
  static std::optional<Animation> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

} // namespace vexxed
