// The two hands with which Vexx holds on to a wall that he can climb: a surface that is marked as climbable, of any
// slope. A hand can be anywhere on it, and also go around its corners.
//
// The rules follow CWallClimber in wall_climber.cpp of Vexx Decompiled.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>

namespace vexxed {

class WallHands {
public:
  enum Side : std::size_t { kLeft, kRight };

  // Puts both hands on what he touched, `aside` to both sides of it if there is room. Returns false if he cannot climb
  // there: it is not marked, or he touched only its edge.
  bool Grab(const SolidWorld& world, const Hit& hit, float aside);
  // Moves a hand along the wall. If it would find no hold there, it stays and this returns false.
  bool Move(const SolidWorld& world, Side side, float right, float up);
  // To undo a movement
  struct Hand {
    Vector place{};
    Vector normal{};  // away from the wall
    std::size_t object = 0; // to which it holds on, in SolidWorld::Objects()
    std::uint32_t types = 0; // Hit::types
  };
  const Hand& Get(Side side) const { return m_hands[side]; }
  void Set(Side side, const Hand& hand) { m_hands[side] = hand; }

  const Vector& Place(Side side) const { return m_hands[side].place; }
  Vector Middle() const;
  float Yaw() const; // where he looks: straight to the wall
  // What they hold on to has moved like this.
  void Carry(const Matrix& change);

  static bool IsClimbable(const Hit& hit) { return (hit.kinds & CollisionMesh::Face::kClimbable) != 0; }

private:
  std::array<Hand, 2> m_hands;
};

} // namespace vexxed
