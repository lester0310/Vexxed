// Reader for the game's models with a skeleton (.atf): Vexx, the other characters and many moving objects.
//
// The container is that of part_file.hpp. The parts used here, inside FILE > MESH, all numbers big-endian:
//   SKEL  group: HDR s32 number of bones; BONE 52 bytes for each: u32 checksum of the name, f32 x 3 and
//         f32 x 4 the place and turn that take a vertex from the model to the bone (the place comes first,
//         then the offset from the parent, f32 x 3, then the turn), s16 parent, flags, sibling, child
//   MTRL  the materials, see materials.hpp
//   VRTS  u32 count, then f32 u, v: the texture coordinates
//   OPS   u16 bits after the point (for the game's own calculation), u16 number of vertices, then three
//         lists for vertices that follow one, two and three bones. Each: u16 number of groups, the groups
//         (u16 bones as byte offsets, u16 vertices whose normal follows each bone, u32 first vertex),
//         u16 number of vertices, the vertices (f32 position x 3, normal x 3; with 2 or 3 bones also the
//         weights of the first two). A list without groups ends after its first number.
//   DLST  u32 size, then triangle strips as commands for the graphics chip
//   CNKS  u16 count, then s32 material, s32 size, s32 start in DLST for each piece
// The vertices are stored as they are when the character is at rest. MORP, the changes for facial
// expressions, is in expression.hpp.
// The rules follow skeleton.cpp and enemies_world_combat_tail.cpp of Vexx Decompiled.
#pragma once

#include "materials.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <algorithm>
#include <vector>

namespace vexxed {

// The smallest box, along the axes, around some points
struct Box {
  std::array<float, 3> low{}, high{};

  void Add(const std::array<float, 3>& point) {
    for (std::size_t i = 0; i < 3; ++i) {
      low[i] = std::min(low[i], point[i]);
      high[i] = std::max(high[i], point[i]);
    }
  }
};

struct Character : MaterialSet {
  struct Bone {
    std::uint32_t nameCrc = 0;
    int parent = -1;                // always before the bone itself; -1 for the first bone
    std::array<float, 3> offset{};  // from the parent
    // Takes a vertex from the model at rest to the bone: move, then turn (x, y, z, w).
    std::array<float, 4> restTurn{};
    std::array<float, 3> restMove{};
  };
  struct Vertex {
    std::array<float, 3> position, normal;
    std::array<float, 3> weights{}; // together 1
    std::array<std::uint16_t, 3> bones{};
    std::uint16_t normalBone = 0; // the bone that turns the normal
  };
  // Commands for the graphics chip. Every number in them has been checked.
  struct Piece {
    std::size_t material = 0;
    std::vector<std::uint8_t> commands;
  };

  std::vector<Bone> bones;
  std::vector<Vertex> vertices;
  std::vector<std::array<float, 2>> coordinates; // of the textures
  std::vector<Piece> pieces;
  std::array<float, 3> low{}, high{}; // corners of the box around the model at rest

  static constexpr int kVertexFormat = 0; // the one that the commands name

  // Returns nothing, and a message in `error`, if the data is not a valid model with a skeleton.
  static std::optional<Character> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

// Human-readable bone names for Vexx and numbered names ("bone_00", ...) for other skeletons.
std::vector<std::string> NameBones(const std::string& model, std::size_t count);

} // namespace vexxed
