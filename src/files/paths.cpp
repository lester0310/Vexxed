#include "paths.hpp"

#include "links.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;

float ReadFloat(const TextPart& part, const char* name) {
  const TextPart* found = part.Find(name);
  const double value = found ? found->Number() : 0;
  return std::isfinite(value) && std::fabs(value) < 1e9 ? static_cast<float>(value) : 0;
}

template <std::size_t kCount> void ReadList(const TextPart& part, const char* name, std::array<float, kCount>& out) {
  const TextPart* found = part.Find(name);
  if (!found || found->numbers.size() < kCount)
    return;
  for (std::size_t i = 0; i < kCount; ++i)
    out[i] = std::isfinite(found->numbers[i]) ? static_cast<float>(found->numbers[i]) : 0;
}

// The shortest way from one turn to the other
std::array<float, 4> Blend(const std::array<float, 4>& from, std::array<float, 4> to, float part) {
  float cosine = 0;
  for (std::size_t i = 0; i < 4; ++i)
    cosine += from[i] * to[i];
  if (cosine < 0) {
    cosine = -cosine;
    for (float& value : to)
      value = -value;
  }
  float first = 1 - part, second = part;
  if (cosine < 0.9999f) {
    const float angle = std::acos(cosine), sine = std::sin(angle);
    first = std::sin(first * angle) / sine;
    second = std::sin(second * angle) / sine;
  }
  std::array<float, 4> out;
  for (std::size_t i = 0; i < 4; ++i)
    out[i] = from[i] * first + to[i] * second;
  return out;
}

Matrix MatrixOf(const std::array<float, 4>& turn) {
  const auto [x, y, z, w] = turn;
  const float square = x * x + y * y + z * z + w * w;
  if (square <= 0)
    return kNoChange;
  const float s = 2 / square;
  return {{{1 - s * (y * y + z * z), s * (x * y - z * w), s * (x * z + y * w), 0},
           {s * (x * y + z * w), 1 - s * (x * x + z * z), s * (y * z - x * w), 0},
           {s * (x * z - y * w), s * (y * z + x * w), 1 - s * (x * x + y * y), 0}}};
}

} // namespace

LevelPath::LevelPath(std::string name, std::uint32_t id, Type type, bool isAbsolute, bool turns, std::vector<Point> points)
    : m_name(std::move(name)), m_id(id), m_type(type), m_isAbsolute(isAbsolute), m_turns(turns), m_points(std::move(points)) {
  MakeParts();
  MakeCurves();
}

std::optional<LevelPath> LevelPath::Read(const TextPart& part) {
  std::vector<Point> points;
  if (const TextPart* nodes = part.Find("nodes"))
    for (const TextPart& node : nodes->parts) {
      if (node.name != "node")
        continue;
      Point& point = points.emplace_back();
      ReadList(node, "pos", point.position);
      ReadList(node, "qrot", point.turn);
      point.duration = std::max(ReadFloat(node, "time"), 0.0f);
      point.pause = std::max(ReadFloat(node, "stoptime"), 0.0f);
      point.tension = ReadFloat(node, "tension");
      point.bias = ReadFloat(node, "bias");
      point.continuity = ReadFloat(node, "continuity");
    }
  if (points.empty())
    return std::nullopt;
  const TextPart* const typePart = part.Find("type");
  const std::string kind = typePart ? typePart->text : "";
  const Type type = SameName(kind, "Closed") ? Type::Loop : SameName(kind, "PingPong") ? Type::ThereAndBack : Type::Once;
  return LevelPath(part.text, static_cast<std::uint32_t>(std::max(ReadFloat(part, "id"), 0.0f)), type,
                   ReadFloat(part, "startatclosestnode") != 0, ReadFloat(part, "userotation") != 0, std::move(points));
}

// CBasePath::CalculateTimes
void LevelPath::MakeParts() {
  float time = 0;
  const auto add = [&](float seconds, std::size_t from, std::size_t to) {
    m_parts.push_back({time, time + seconds, from, to});
    time += seconds;
  };
  const std::size_t count = m_points.size();
  for (std::size_t i = 0; i < count; ++i) {
    if (i > 0)
      add(m_points[i].duration, i - 1, i);
    add(m_points[i].pause, i, i);
  }
  if (m_type == Type::Loop && count > 1)
    add(m_points[0].duration, count - 1, 0);
  if (m_type == Type::ThereAndBack)
    for (std::size_t i = count - 1; i > 0; --i) {
      add(m_points[i].duration, i, i - 1);
      if (i > 1) // the pause at the first point belongs to the next round
        add(m_points[i - 1].pause, i - 1, i - 1);
    }
  m_length = time;
}

// CBasePath::CalculateSplineCoefficients: a curve of Kochanek and Bartels. For the second point of each piece, the original
// takes the bias of the first one.
void LevelPath::MakeCurves() {
  const std::size_t count = m_points.size();
  const bool isLoop = m_type == Type::Loop;
  for (std::size_t i = 0; i < count; ++i) {
    const auto at = [&](std::size_t next) { return isLoop ? next % count : std::min(next, count - 1); };
    const Point &point = m_points[i], &next = m_points[at(i + 1)];
    const Vector before = m_points[i > 0 ? i - 1 : isLoop ? count - 1 : 0].position, after = m_points[at(i + 2)].position;
    const Vector in = point.position - before, way = next.position - point.position, out = after - next.position;
    const Vector leaving = (in * ((1 - point.tension) * (1 + point.continuity) * (1 + point.bias)) +
                            way * ((1 - point.tension) * (1 - point.continuity) * (1 - point.bias))) * 0.5f;
    const Vector arriving = (way * ((1 - next.tension) * (1 + next.continuity) * (1 - point.bias)) +
                             out * ((1 - next.tension) * (1 - next.continuity) * (1 + point.bias))) * 0.5f;
    m_curves.push_back({point.position, leaving, way * 3 - leaving * 2 - arriving, leaving + arriving - way * 2});
  }
}

float LevelPath::Wrap(float time) const {
  if (m_type == Type::Once || m_length <= 0)
    return std::clamp(time, 0.0f, m_length);
  const float rest = std::fmod(time, m_length);
  return rest < 0 ? rest + m_length : rest;
}

std::size_t LevelPath::FindPart(float time) const {
  std::size_t found = m_parts.size() - 1;
  for (std::size_t i = 0; i < m_parts.size(); ++i) {
    const Part& part = m_parts[i];
    if (time > part.end)
      continue;
    if (part.IsWaiting())
      return i;
    if (time < part.end)
      return std::min(found, i);
    found = std::min(found, i); // exactly at the end: unless it waits there
  }
  return found;
}

LevelPath::Spot LevelPath::Find(float time) const {
  time = Wrap(time);
  const Part& part = m_parts[FindPart(time)];
  if (part.IsWaiting() || part.end <= part.begin)
    return {part.to, part.to, 0};
  const float done = (time - part.begin) / (part.end - part.begin);
  if (m_type == Type::ThereAndBack && part.to < part.from) // the same curve, backwards
    return {part.to, part.from, 1 - done};
  return {part.from, part.to, done};
}

// Unitize: measures each curve in a few straight steps
LevelPath LevelPath::ByDistance() const {
  constexpr int kSteps = 4;
  std::vector<Point> points = m_points;
  points[0].duration = 0;
  for (std::size_t i = 1; i < points.size(); ++i) {
    const auto& [start, linear, square, cubic] = m_curves[i - 1];
    Vector last = start;
    points[i].duration = 0;
    for (int step = 1; step <= kSteps; ++step) {
      const float t = static_cast<float>(step) / kSteps;
      const Vector next = start + (linear + (square + cubic * t) * t) * t;
      points[i].duration += vector_math::Length(next - last);
      last = next;
    }
  }
  if (m_type == Type::Loop) { // from the last one back to the first
    const auto& [start, linear, square, cubic] = m_curves.back();
    Vector last = start;
    for (int step = 1; step <= kSteps; ++step) {
      const float t = static_cast<float>(step) / kSteps;
      const Vector next = start + (linear + (square + cubic * t) * t) * t;
      points[0].duration += vector_math::Length(next - last);
      last = next;
    }
  }
  return LevelPath(m_name, m_id, m_type, m_isAbsolute, m_turns, std::move(points));
}

LevelPath LevelPath::WithLengthOne() const {
  std::vector<Point> points = ByDistance().m_points;
  points[0].duration = 0;
  float total = 0;
  for (const Point& point : points)
    total += point.duration;
  if (total > 0)
    for (Point& point : points)
      point.duration /= total;
  return LevelPath(m_name, m_id, m_type, m_isAbsolute, m_turns, std::move(points));
}

Vector LevelPath::Position(float time) const {
  const Spot spot = Find(time);
  const auto& [start, linear, square, cubic] = m_curves[spot.point];
  if (spot.point == spot.next)
    return start;
  const float t = spot.part;
  return start + (linear + (square + cubic * t) * t) * t;
}

Matrix LevelPath::Turn(float time) const {
  const Spot spot = Find(time);
  return MatrixOf(Blend(m_points[spot.point].turn, m_points[spot.next].turn, spot.part));
}

std::size_t LevelPath::ClosestPoint(const Vector& position) const {
  const auto distance = [&](const Point& point) { return Dot(point.position - position, point.position - position); };
  const auto closest = std::min_element(m_points.begin(), m_points.end(),
                                        [&](const Point& a, const Point& b) { return distance(a) < distance(b); });
  return static_cast<std::size_t>(closest - m_points.begin());
}

} // namespace vexxed
