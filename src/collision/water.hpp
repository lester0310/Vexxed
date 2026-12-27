// A part of a level that is full of water. It stops nobody, but Vexx swims in it.
//
// CRegion in region.cpp of Vexx Decompiled.
#pragma once

#include "files/collision.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace vexxed {

struct Water {
  // All but a mesh are 1 wide, high and deep; `place` gives them their size.
  enum class Shape { Box, Cylinder, Sphere, Mesh };

  Shape shape = Shape::Box;
  Matrix place = kNoChange; // from the shape to the level
  std::shared_ptr<const CollisionMesh> mesh;
  float drag = 0; // how much it slows him down; usually 1 or 2
  std::size_t object = 0; // of the level, whose place it has
  std::vector<Water> added, removed; // other shapes that belong to it, and those where it has holes

  bool Contains(const Vector& point) const;
  void Move(std::size_t object, const Matrix& place); // it, or the parts of it that belong to this object
};

// Whether a point is in what a mesh encloses; both in the space of the mesh
bool IsInMesh(const CollisionMesh& mesh, const Vector& point);

} // namespace vexxed
