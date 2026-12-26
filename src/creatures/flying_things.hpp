// Things that creatures throw or spit at Vexx: they fly until they hit him or something solid. It draws nothing.
#pragma once

#include "collision/solid_world.hpp"
#include "creatures/creature.hpp"
#include "files/vector.hpp"

#include <cstddef>
#include <vector>

namespace vexxed {

// The speed that carries something to a place this far away in this time.
Vector SpeedToReach(const Vector& way, float seconds, float gravity);
// How fast it must go up so that its way is this high above the start in the middle. 0 if there is no such way
float SpeedToRise(const Vector& way, float height, float gravity);

// How far the body of Vexx is from this point; below 0 inside of it
float DistanceToPrey(const Prey& prey, const Vector& point);

struct FlyingThing {
  Vector position{}, velocity{};
  float gravity = 0;    // in the units of the level: 9.8 is that of Vexx
  float radius = 0.3f;  // for Vexx
  float solid = 0.1f;   // for what is solid
  float damage = 1;
  float lasts = 7;      // seconds
  float staysInWall = 0; // seconds until it disappears after it has hit something solid
  std::size_t kind = 0, owner = 0; // for the caller
  std::size_t number = 0;          // set by FlyingThings, different for each one
  float age = 0;
  bool isStuck = false;
};

class FlyingThings {
public:
  struct Event {
    enum class Kind { HitVexx, HitWall, Over };
    Kind kind;
    FlyingThing thing;
  };

  std::size_t Add(FlyingThing thing); // returns its number
  const std::vector<FlyingThing>& All() const { return m_things; }
  // `prey`: null if Vexx is not there
  const std::vector<Event>& Update(float seconds, const SolidWorld& world, const Prey* prey);

private:
  bool Step(FlyingThing& thing, const SolidWorld& world, const Prey* prey); // false: it is over

  std::vector<FlyingThing> m_things;
  std::vector<Event> m_events;
  std::size_t m_next = 0;
  float m_waiting = 0;
};

} // namespace vexxed
