// Reader for the collision of a fixed model (.mtf): the triangles that nothing can pass through.
//
// They are separate from the triangles that are drawn, and usually fewer. The container is that of
// part_file.hpp; the parts are in the group STAT inside FILE > COLL:
//   Vect  the corners, 3 x f32 each
//   SBou  the cube around everything: smallest and largest x, then y, then z
//   Face  u32 count, then 13 bytes for each triangle: u32 flags, 3 x the lower 16 bits of a corner's
//         number, 3 x the upper 8 bits
//   FaLi  u32 count, then numbers of triangles: 2 bytes each, or 3 if there are more than 65535 triangles
//   OcNo  u32 count, then the nodes of a tree. Each node is a cube; its children are the eighths of it.
//         u32 header: 0xF0000000 how many children, 0x0F000000 if their numbers have 3 bytes and not 2,
//         0xFF0000 which of the eight exist. Then the numbers of the children, or, for a node without
//         children, u32: which part of FaLi it has (lower 24 bits). The count is in the lower 16 bits of the
//         header and the upper 8 bits of that number.
// Beside STAT there is an optional part MTRL: a text that describes the materials of the surfaces, one after the other:
//   *MATERIAL = "name" { *Friction = -1.0 *Flags = 0 ... }
// The other properties (damage, bounces and so on) are not read yet.
// Unlike in the rest of the container, the numbers in Face, FaLi and OcNo are little-endian, except the counts
// at the start. The rules follow the collision_octree files of Vexx Decompiled, and for the materials
// also material.cpp, text_file_parser.cpp and text_file.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct CollisionMesh {
  using Vector = std::array<float, 3>;

  struct Face {
    // The kinds that are known. Vexx is stopped by all of them.
    enum Kind : std::uint32_t { kLedge = 2, kClimbable = 4, kMonkeyBar = 8, kSlippery = 0x10, kNoWallGrab = 0x20 };

    std::array<std::uint32_t, 3> corners;
    Vector normal; // length 1, or 0 for a triangle without a surface
    std::uint32_t flags;

    // Only what the triangle itself says; CollisionMesh::Kinds() has all.
    std::uint32_t Kinds() const { return flags >> 16 & 0xFF; }
    std::size_t Material() const { return flags & 0xFFFF; } // counted from 1; 0 for none
    // Edges and corners where the surface continues in a way that nothing can get caught on them
    bool SkipsEdge(std::size_t i) const { return (flags & 0x40000000u >> i) != 0; }
    bool SkipsCorner(std::size_t i) const { return (flags & 0x08000000u >> i) != 0; }
  };
  struct Material {
    float friction = -1;     // less than 0 if the material leaves it to the object
    std::uint32_t kinds = 0; // the same as those of the faces
    std::uint32_t types = 0; // what it is made of, such as grass or stone: GroundSound in sound_player.hpp has the list
    // It hurts who touches it, such as lava. CMaterial::Apply2
    float damage = 0;           // a second; below 0 it heals
    std::uint32_t damagees = 0; // the kinds of objects, bits of LinkedLevel::Type::kinds
    int damageKind = 0;         // HarmKind
    Vector carries{}; // so fast it moves Vexx along the axes of its object, such as the belt of a conveyor
    bool Hurts(std::uint32_t kinds) const { return damage != 0 && (damagees & kinds) != 0; }
  };
  // A box or a ball, which an object can have beside its triangles or instead of them. CCollisionPart in CollisionPart.cpp
  struct Shape {
    enum class Kind { Box, Ball };
    Kind kind = Kind::Box;
    Vector middle{}, half{}; // of a ball, all three are its radius
    int bone = -1;           // that it moves with; `middle` is seen from there
    bool isSolid = true;     // or else it is only felt
  };
  struct Node {
    Vector low{}, high{};
    std::vector<std::uint32_t> children; // always after the node itself
    std::uint32_t firstFace = 0, faces = 0; // in `faceLists`
  };

  std::vector<Vector> corners;
  std::vector<Face> faces;
  std::vector<std::uint32_t> faceLists;
  std::vector<Node> nodes; // the first one contains all others
  std::vector<Material> materials;
  std::vector<Shape> shapes;

  // The friction of this face's material, or `other`, that of the object, if the material does not say.
  float Friction(const Face& face, float other) const {
    const Material* const material = MaterialOf(face);
    return material != nullptr && material->friction >= 0 ? material->friction : other;
  }
  // The kinds of this face and of its material together. Either of them is enough.
  std::uint32_t Kinds(const Face& face) const {
    const Material* const material = MaterialOf(face);
    return face.Kinds() | (material != nullptr ? material->kinds : 0);
  }
  // Nothing if it has none, or if there is no such material.
  const Material* MaterialOf(const Face& face) const {
    const std::size_t number = face.Material();
    return number > 0 && number <= materials.size() ? &materials[number - 1] : nullptr;
  }

  // Whether the model has any collision.
  static bool HasCollision(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not valid.
  static std::optional<CollisionMesh> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

} // namespace vexxed
