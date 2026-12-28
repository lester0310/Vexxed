#include "way_points.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace vexxed {
namespace {

float FlatDistance(const Vector& a, const Vector& b) { return vector_math::Length({a[0] - b[0], 0, a[2] - b[2]}); }

} // namespace

WayPoints WayPoints::Read(const TextPart& data) {
  WayPoints out;
  if (const TextPart* const points = data.Find("navnodes"))
    for (const TextPart& part : points->parts) {
      Point& point = out.m_points.emplace_back();
      if (const TextPart* const place = part.Find("pos"); place && place->numbers.size() == 3)
        for (std::size_t i = 0; i < 3; ++i)
          point.position[i] = static_cast<float>(place->numbers[i]);
      if (const TextPart* const radius = part.Find("tolerance"))
        point.radius = static_cast<float>(radius->Number(1));
    }
  if (const TextPart* const links = data.Find("navlinks"))
    for (const TextPart& part : links->parts) {
      const TextPart *const from = part.Find("startnode"), *const to = part.Find("endnode");
      const auto count = static_cast<double>(out.m_points.size());
      const double a = from ? from->Number(-1) : -1, b = to ? to->Number(-1) : -1;
      if (!(a >= 0 && a < count && b >= 0 && b < count))
        continue;
      const auto first = static_cast<std::size_t>(a), second = static_cast<std::size_t>(b);
      out.m_points[first].next.push_back(second);
      out.m_points[second].next.push_back(first);
    }
  return out;
}

std::size_t WayPoints::Nearest(const Vector& place) const {
  const auto found = std::min_element(m_points.begin(), m_points.end(), [&](const Point& a, const Point& b) {
    return vector_math::Length(vector_math::operator-(a.position, place)) < vector_math::Length(vector_math::operator-(b.position, place));
  });
  return found == m_points.end() ? kNone : static_cast<std::size_t>(found - m_points.begin());
}

bool WayPoints::IsAt(const Vector& place, std::size_t point) const {
  return point < m_points.size() && FlatDistance(m_points[point].position, place) <= m_points[point].radius;
}

std::vector<std::size_t> WayPoints::FindWay(std::size_t from, std::size_t to) const {
  if (from >= m_points.size() || to >= m_points.size())
    return {};
  using Reached = std::pair<float, std::size_t>;
  std::priority_queue<Reached, std::vector<Reached>, std::greater<>> open;
  std::vector<float> lengths(m_points.size(), std::numeric_limits<float>::infinity());
  std::vector<std::size_t> after(m_points.size(), kNone);
  // From the end to the start, so that the way can be read forwards
  lengths[to] = 0;
  open.push({0.0f, to});
  while (!open.empty()) {
    const auto [length, point] = open.top();
    open.pop();
    if (point == from)
      break;
    if (length > lengths[point])
      continue;
    for (const std::size_t next : m_points[point].next)
      if (const float sum = length + vector_math::Length(vector_math::operator-(m_points[next].position, m_points[point].position)); sum < lengths[next]) {
        lengths[next] = sum;
        after[next] = point;
        open.push({sum, next});
      }
  }
  std::vector<std::size_t> way;
  for (std::size_t point = after[from]; point != kNone; point = after[point])
    way.push_back(point);
  return way;
}

} // namespace vexxed
