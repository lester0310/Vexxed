// Readers for the facial expressions of the characters. Both containers are those of part_file.hpp, all numbers are big-endian.
//
// A model with a skeleton (.atf) can have targets: other places for some of its vertices, for example with a closed eye. They are in
// FILE > MESH > MORP:
//   TGTS  s32 number of targets, s32 count, a u16 for each set: its group of vertices in OPS, see character.hpp;
//         s32 count, then s16 number of sets and s16 first set for each range; s16 range for each target
//   TDAT  f32 version 1.3; u16 count, then f32 x 3 and 4 unused bytes for each point: how far a vertex moves;
//         u16 number of sets, then u16 number of points, u16 unused and s32 first point for each set;
//         the same 8 bytes for each target, with its sets, which TGTS also tells
//
// An expression (.msf) tells how strong each target is over time. The parts, inside STRM:
//   HDR   f32 version 1.1, s32 0, s16 number of targets of the model, s16 number of frames, f32 length (the game calculates it again),
//         s32 frames per second, s32 format: 1, packed, in every expression of the game; s32 number of curves
//   CMPR  s16 frames in a block, s16 number of blocks, f32 size of one step, s32 size, the blocks; s32 count, then the start of each
//         block and the end of the last, s32. A block has one curve of bit_curve.hpp for each target
//   SUBS  s32 target for each curve
// The rules follow morph_stream.cpp, morph_decode.cpp, morph_targets.cpp and dynamic_mesh_morph_targets.cpp of Vexx Decompiled.
#pragma once

#include "vector.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct ExpressionTargets {
  struct Move {
    std::uint32_t vertex = 0; // in Character::vertices
    Vector move{};            // added to its position, times the strength of the target. The normal does not change
  };

  std::vector<std::vector<Move>> targets; // vertices that stay where they are have no entry

  static bool HasTargets(const std::vector<std::uint8_t>& model);

  // Returns nothing, and a message in `error`, if the model has no valid targets.
  static std::optional<ExpressionTargets> Parse(const std::vector<std::uint8_t>& model, std::string& error);
};

struct Expression {
  std::vector<std::size_t> targets; // of the model, one for each curve
  std::size_t modelTargets = 0;     // how many targets the model must have
  std::size_t frames = 0;
  int framesPerSecond = 0;
  // All curves of the first frame, then those of the second, and so on; 1 is the full target. Some are outside of 0 to 1: the game
  // ignores strengths below 0.05, and adds up the others to 1 at most (morph_evaluate.cpp, morph_targets.cpp).
  std::vector<float> strengths;

  // In seconds.
  float Length() const { return static_cast<float>(frames - 1) / static_cast<float>(framesPerSecond); }

  static bool IsExpression(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid expression.
  static std::optional<Expression> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

} // namespace vexxed
