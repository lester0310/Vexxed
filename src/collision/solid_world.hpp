// Finds out where something round that moves through a level meets a solid surface.
//
// The rules follow collision_octree_sphere_collision.cpp and intersection.cpp of Vexx Decompiled: surfaces
// stop only what comes from their front, and edges and corners count too.
#pragma once

#include "collision/water.hpp"
#include "files/collision.hpp"
#include "files/matrix.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace vexxed {

class GameHitTest;

// The way back. Nothing if the matrix makes everything flat.
std::optional<Matrix> Invert(const Matrix& m);

struct Hit {
  float fraction;              // how much of the movement is possible, from 0 to 1
  std::array<float, 3> point;  // where they touch
  std::array<float, 3> normal; // away from where they touch, length 1
  std::array<float, 3> surface; // that of the triangle; different from `normal` at its edges and corners
  const CollisionMesh::Face* face;
  // Where the edge of the triangle goes that was touched. All zero inside of the triangle and at its corners.
  std::array<float, 3> edge{};
  // That of the material, or else of the object that was hit. 1 is normal, 0 is without any. Only SolidWorld sets it.
  float friction = 1;
  std::uint32_t kinds = 0; // those of the triangle and its material: CollisionMesh::Face::Kind. Only SolidWorld sets them.
  std::uint32_t types = 0; // what the surface is made of, also from the material or the object: CollisionMesh::Material::types. Only SolidWorld sets them.
  std::size_t object = 0;  // its number in SolidWorld::Objects()
  bool isPushable = false; // Vexx can push what was hit
  const CollisionMesh::Material* material = nullptr; // may be missing. Only SolidWorld sets it.
};

// Where an edge of a triangle goes, length 1. Edge 0 is from corner 0 to corner 1.
std::array<float, 3> EdgeOf(const CollisionMesh& mesh, const CollisionMesh::Face& face, std::size_t number);

// The same for a box or a ball. They have no surface of their own: `face` is an empty one without a material.
std::optional<Hit> FindHit(const CollisionMesh::Shape& shape, const std::array<float, 3>& start, const std::array<float, 3>& movement, float radius);

// CCollision::GetBouncedMovement / BouncedMovement: remaining movement after the hit, mirrored across hit.normal.
std::array<float, 3> BouncedMovement(const Hit& hit, const std::array<float, 3>& movement);

// How far a point is outside of a box or a ball. Inside, it is less than 0.
float DistanceTo(const CollisionMesh::Shape& shape, const std::array<float, 3>& point);

// CCylinderCollisionPart::SignedDistanceToBoundary: distance from a local point to an upright cylinder (negative inside).
// Shapes whose width (x) and depth (z) differ return 0.
float SignedDistanceToCylinder(const std::array<float, 3>& point, const std::array<float, 3>& size);

// CCollisionOctree::SignedDistanceToBoundary / COctreeCollisionPart::SignedDistanceToBoundary:
// signed distance from a local point to the closest face of the mesh (negative on the back side).
float SignedDistanceToBoundary(const CollisionMesh& mesh, const std::array<float, 3>& point);

// The first hit of a ball that starts here and moves this far in a straight line. This is the port's own version.
std::optional<Hit> FindHit(const CollisionMesh& mesh, const std::array<float, 3>& start,
                           const std::array<float, 3>& movement, float radius);

// Something upright that does not stop anybody, but can be climbed
struct Pole {
  std::array<float, 3> middle{};
  float half = 0; // of its length
  float yaw = 0;  // radians
  std::size_t object = static_cast<std::size_t>(-1); // its number in the level
  bool isActive = true; // else nobody can hold it
  std::uint32_t types = 0; // what it is made of, as in Hit

  void Put(const Matrix& place); // PoleTopExtent and PoleBottomExtent: its size is its length
};

// All solid things of a level. In builds with VEXXED_GAME_CODE, the hit test is that of the original game.
class SolidWorld {
public:
#ifdef VEXXED_GAME_CODE
  static constexpr const char* kHitTest = "the original game's code";
#else
  static constexpr const char* kHitTest = "the port's version";
#endif

  // Returns the number of the mesh.
  std::size_t AddMesh(CollisionMesh mesh);
  // `friction` and `types` are for the surfaces whose material has none of its own: Level::Solid has them.
  // Returns its number in Objects(), or nothing if it is flat or empty.
  std::optional<std::size_t> Place(std::size_t mesh, const Matrix& place, float friction = 1, std::uint32_t types = 0);
  void Move(std::size_t object, const Matrix& place);
  // Where the bones of the object are, seen from it, for the shapes that move with them. Before that they are nowhere.
  bool HasBones(std::size_t object) const { return !m_objects[object].bones.empty(); }
  void Pose(std::size_t object, const std::vector<Matrix>& bones);
  // Whether it stops anybody. TouchObject also finds those that do not.
  void SetSolid(std::size_t object, bool isSolid) { m_objects[object].isSolid = isSolid; }
  void SetPushable(std::size_t object) { m_objects[object].isPushable = true; }

  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  // `except` is an object that does not count, such as the one that moves.
  std::optional<Hit> FindHit(const std::array<float, 3>& start, const std::array<float, 3>& movement, float radius, std::size_t except = kNone) const;

  // The first hit with each object. For something that only feels what is there, but is not stopped.
  std::vector<Hit> FindTouches(const std::array<float, 3>& start, const std::array<float, 3>& movement, float radius) const;

  // Whether a ball that does not move reaches its surface, from any side.
  bool Overlaps(std::size_t object, const std::array<float, 3>& middle, float radius) const;

  // CCollisionGeometry::SignedDistanceToBoundary: signed distance from a world point to this object's closest part or face.
  float SignedDistanceToBoundary(std::size_t object, const std::array<float, 3>& point) const;

  std::optional<Hit> TouchObject(std::size_t object, const std::array<float, 3>& start, const std::array<float, 3>& movement, float radius) const;

  // Where the ball ends when it slides along what it hits. `climbs`: up along steep walls, too; else only along their side
  std::array<float, 3> Slide(std::array<float, 3> start, std::array<float, 3> movement, float radius, bool climbs = true) const;

  struct Object {
    std::size_t mesh;
    Matrix place, inverse;   // from the mesh to the level, and back
    float scale;
    float friction;
    std::uint32_t types;
    std::array<float, 3> low, high; // corners of the box around it, in the level
    bool isSolid = true;
    bool isPushable = false; // Vexx can push it
    // For each shape of the mesh, if one of them moves with a bone: from the bone to the object, and back
    std::vector<std::pair<Matrix, std::optional<Matrix>>> bones{};
    std::array<float, 3> scales{1, 1, 1}; // along each axis of its own; `scale` is the first
  };
  void SetPoles(std::vector<Pole> poles) { m_poles = std::move(poles); }
  const std::vector<Pole>& Poles() const { return m_poles; }
  void MovePole(std::size_t object, const Matrix& place); // the number of the object in the level
  void SetPole(std::size_t object, bool isActive);
  void SetWater(std::vector<Water> water) { m_water = std::move(water); }
  void MoveWater(std::size_t object, const Matrix& place); // the number of the object in the level
  const Water* FindWater(const std::array<float, 3>& point) const; // the water at this place, or null

  const std::vector<CollisionMesh>& Meshes() const { return m_meshes; }
  const std::vector<Object>& Objects() const { return m_objects; }

private:
  void FindBox(Object& object) const;
  std::optional<Hit> HitObject(const Object& object, const std::array<float, 3>& start,
                               const std::array<float, 3>& movement, float radius, bool alsoFelt) const;

  std::vector<CollisionMesh> m_meshes;
#ifdef VEXXED_GAME_CODE
  std::vector<std::shared_ptr<const GameHitTest>> m_hitTests; // one for each mesh
#endif
  std::vector<Object> m_objects;
  std::vector<Pole> m_poles;
  std::vector<Water> m_water;
};

} // namespace vexxed
