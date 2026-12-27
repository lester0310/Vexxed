#include "water.hpp"

#include "collision/solid_world.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;

// From the level to the shape. The sides of a shape stay at right angles.
Vector Inside(const Matrix& place, const Vector& point) {
  Vector out{};
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const Vector side = {place[0][axis], place[1][axis], place[2][axis]};
    const float size2 = Dot(side, side);
    // Nothing is inside of something flat.
    out[axis] = size2 > 0 ? Dot(point - Vector{place[0][3], place[1][3], place[2][3]}, side) / size2 : 1000;
  }
  return out;
}

// COctreeCollisionPart::ContainsPoint: between a surface above, seen from above, and one below, seen from below
bool IsInMesh(const CollisionMesh& mesh, const Vector& point) {
  if (mesh.nodes.empty())
    return false;
  const Vector &low = mesh.nodes[0].low, &high = mesh.nodes[0].high;
  for (std::size_t i = 0; i < 3; ++i) {
    if (point[i] < low[i] || point[i] > high[i])
      return false;
  }
  const float top = high[1] + 1, bottom = low[1] - 1;
  return FindHit(mesh, {point[0], top, point[2]}, {0, point[1] - top, 0}, 0) &&
         FindHit(mesh, {point[0], bottom, point[2]}, {0, point[1] - bottom, 0}, 0);
}

} // namespace

void Water::Move(std::size_t moved, const Matrix& to) {
  if (object == moved)
    place = to;
  for (auto* parts : {&added, &removed})
    for (Water& part : *parts)
      part.Move(moved, to);
}

bool Water::Contains(const Vector& point) const {
  const auto has = [&](const Water& other) { return other.Contains(point); };
  if (std::any_of(removed.begin(), removed.end(), has))
    return false;
  if (std::any_of(added.begin(), added.end(), has))
    return true;
  constexpr float kHalf = 0.5f;
  const auto [x, y, z] = Inside(place, point);
  switch (shape) {
  case Shape::Box:
    return std::fabs(x) <= kHalf && std::fabs(y) <= kHalf && std::fabs(z) <= kHalf;
  case Shape::Cylinder:
    return x * x + z * z <= kHalf * kHalf && std::fabs(y) <= kHalf;
  case Shape::Sphere:
    return x * x + y * y + z * z <= kHalf * kHalf;
  case Shape::Mesh:
    return mesh && IsInMesh(*mesh, {x, y, z});
  }
  return false;
}

} // namespace vexxed
