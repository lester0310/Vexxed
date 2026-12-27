// Platforms that turn under a weight: seesaws, tipping stones, and logs that roll. Without graphics. The rules follow
// CAngularPhysics in AngularPhysics.cpp and CActor::ResolveCollisionToSpinningObject of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

namespace vexxed {

// For each axis of the object: x, y and z. Angles in radians.
struct TiltSettings {
  Vector inertia{};    // how hard it is to turn; 0: it does not turn around this axis
  Vector mostSpeed{};  // a second
  Vector friction{};   // slows it down evenly
  Vector spring{};     // pulls it back to 0
  Vector least{}, most{}; // it stays above -least and below most; both 0: it can go all the way round
  Vector bounce{};     // the part of the speed that comes back at these ends

  void Apply(const TextPart& settings); // actor_variables, first of the type and then of the object
  bool Turns() const { return inertia[0] > 0 || inertia[1] > 0 || inertia[2] > 0; }
};

class Tilter {
public:
  explicit Tilter(const TiltSettings& settings) : m_settings(&settings) {}

  // Something of this mass comes against it. `levers`: how far each axis moves the touched point against `speed` when it turns
  // by 1. `speed` is that of the thing, along the same line.
  void Hit(float mass, const Vector& levers, float speed);
  // `torque`: of all that stands on it, around its own axes. Returns how far it turns around them, in degrees.
  Vector Update(const Vector& degrees, const Vector& torque, float seconds);
  // Nothing happens until somebody comes.
  bool IsAtRest(const Vector& degrees) const;
  void Stop() { m_speed = {}; }
  Vector DegreesPerSecond() const;

private:
  const TiltSettings* m_settings;
  Vector m_speed{}; // radians a second
};

} // namespace vexxed
