// The camera that follows Vexx through a level.
//
// The rules follow CFreeFollowCameraBehavior in water_mesh_simulation.cpp of Vexx Decompiled. One thing is
// different: when a wall is between them, this camera moves in front of the wall at once. If it gets too close
// to him, it rises and goes to a side with more room. The game goes around first and may lose sight of him. Only the calculation, so that it can be tested without a window.
#pragma once

#include "collision/solid_world.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"

namespace vexxed {

struct FollowControls {
  float turnRight = 0, turnUp = 0;       // from -1 to 1, as long as a key or stick is held
  float degreesRight = 0, degreesUp = 0; // at once, from the mouse
};

class FollowCamera {
public:
  static constexpr float kFieldOfView = 60; // degrees from the top to the bottom of the picture
  static constexpr float kDistance = 4;      // from the target, if nothing is in the way

  Vector eye{};
  Vector lookAt{};

  // Goes behind something that looks into this direction (radians, like Vexx::yaw).
  void Start(const Vector& target, float yaw);

  // One step of the game, a sixtieth of a second. `velocity`: that of the target
  void Step(const SolidWorld& world, const Vector& target, const Vector& velocity, const FollowControls& controls);

  // The direction in which it looks, like Vexx::yaw
  float Yaw() const;

private:
  Vector m_place{};             // where it would be without walls
  float m_room = kDistance;     // how far from the target the walls let it be
  float m_turnSpeed = 0;
  float m_height = 0;           // how much higher or lower the player wants it
  float m_side = 1;             // to which side it last went around a wall
  float m_lift = 0;             // how much higher it is because it has no room behind him
  float m_heightBlend = 0.003f;
  float m_lookBlend = 0.05f;
  float m_lookTime = 0;         // how long it still looks up or down quickly
  Vector m_ahead{};             // looks a little to where the target goes
  float m_lookOffset = 0;
};

// From the level to a camera at `eye`
Matrix LookFrom(const Vector& eye, const Vector& lookAt);

} // namespace vexxed
