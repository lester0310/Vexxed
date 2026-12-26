// The way points of a level: places on the ground, and which of them have a free way between them. Rex finds his way with them.
//
// NAVDATA in an .ati file: NAVNODES with NAVNODE (POS, TOLERANCE: who is this near has arrived, CONNECTIONS: numbers of links),
// and NAVLINKS with NAVLINK (STARTNODE, ENDNODE). The rules follow NavData.cpp of Vexx Decompiled.
#pragma once

#include "compiled_text.hpp"
#include "vector.hpp"

#include <cstddef>
#include <utility>
#include <vector>

namespace vexxed {

class WayPoints {
public:
  struct Point {
    Vector position{};
    float radius = 1;
    std::vector<std::size_t> next; // where one can go from here
  };
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

  WayPoints() = default;
  explicit WayPoints(std::vector<Point> points) : m_points(std::move(points)) {}
  static WayPoints Read(const TextPart& data);

  bool IsEmpty() const { return m_points.empty(); }
  const Point& operator[](std::size_t point) const { return m_points[point]; }
  std::size_t Nearest(const Vector& place) const; // only looks from above; kNone if there are no points
  bool IsAt(const Vector& place, std::size_t point) const; // the same
  // The shortest way, without the point where it starts. Empty if there is none
  std::vector<std::size_t> FindWay(std::size_t from, std::size_t to) const;

private:
  std::vector<Point> m_points;
};

} // namespace vexxed
