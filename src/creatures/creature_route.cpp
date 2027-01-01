// The way of a creature that walks along the points of a path. The original does not have this: there, all walk to and fro anywhere.
// And the way in which a blow pushes one.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <cmath>
#include <cstddef>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

Vector Creature::NextOnRoute() {
  constexpr float kNear = 1; // meters. Then it goes to the next one
  const std::size_t last = m_route.points.size() - 1;
  if (Length(Flat(m_route.points[m_route.next] - position)) < kNear) {
    if (m_route.isRound) {
      m_route.next = m_route.next == last ? 0 : m_route.next + 1;
    } else if (last > 0) {
      m_route.goesBack = m_route.next == last || (m_route.goesBack && m_route.next > 0);
      m_route.next = m_route.goesBack ? m_route.next - 1 : m_route.next + 1;
    }
  }
  return m_route.points[m_route.next];
}

Vector Creature::PushWay(const Blow& blow, const Prey& prey) const {
  // CPlayerAttack::BounceVictimBack. Away from Vexx or from the point of the blow is a direction in space, not along the ground: what
  // stands lower than his middle is also pushed down, and so rises less (the third slash lifts a Puggle with 4.9 m/s and not 6;
  // measured in the test level, tests/physics/puggle_slashed).
  const Vector ahead = {-std::sin(prey.yaw), 0, -std::cos(prey.yaw)};
  switch (blow.way) {
  case Blow::Way::ForwardAway: // IsFacing: what is behind him goes the other way
    return Dot(ahead, position - prey.position) < 0 ? ahead * -1 : ahead;
  case Blow::Way::FromVexx:
    return Direction(position - prey.position, ahead);
  case Blow::Way::FromPoint:
    return Direction(position - blow.to, ahead);
  default:
    return ahead;
  }
}

} // namespace vexxed
