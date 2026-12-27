// The two hands with which Vexx holds on to a ledge: a surface that is marked as one, at the top of a wall.
//
// The rules follow CShimmyProbe in enemies_wallclimber.cpp of Vexx Decompiled.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>

namespace vexxed {

class LedgeHands {
public:
  enum Side : std::size_t { kLeft, kRight };

  // Looks for a hold near both of these places. `left` and `right`: as he sees them when he looks at the wall
  bool Grab(const SolidWorld& world, const Vector& left, const Vector& right);
  // The same at the top of a wall in front of him, on which he climbs. `body` and `yaw`: where he is, and where he looks
  bool GrabAbove(const SolidWorld& world, const Vector& body, float yaw);
  // Whether both hands still have a hold.
  bool Hold(const SolidWorld& world) const;
  // Moves a hand along the ledge, also around a corner. `distance`: more than 0 is to the right. If there is no hold,
  // the hand stays where it was. `body` and `yaw`: where he is, and where he looks
  bool Move(const SolidWorld& world, Side side, float distance, const Vector& body, float yaw);

  const Vector& Place(Side side) const { return m_hands[side].place; }
  Vector Middle() const;
  // Where he looks: straight to the wall. `yaw`: the answer if the hands are too close to each other to tell
  float Yaw(float yaw) const;

  std::size_t Object() const { return m_hands[kLeft].object; } // to which they hold on, in SolidWorld::Objects()
  std::uint32_t Types() const { return m_hands[kLeft].types; } // what that is made of: Hit::types
  // It has moved like this.
  void Carry(const Matrix& change);

private:
  struct Hand {
    Vector place{};
    float away = 0; // the direction away from the wall, as an angle: 0 is larger z, a quarter turn is larger x
    std::size_t object = 0;
    std::uint32_t types = 0; // Hit::types
  };
  static bool FindHold(const SolidWorld& world, Hand& hand);
  static bool TryHold(const SolidWorld& world, Hand& hand, const Vector& start, const Vector& movement);

  std::array<Hand, 2> m_hands;
};

} // namespace vexxed
