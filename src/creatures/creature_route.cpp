// The way of a creature that walks along the points of a path. The original does not have this: there, all walk to and fro anywhere.
#include "creature.hpp"
#include "creature_helpers.hpp"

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

} // namespace vexxed
