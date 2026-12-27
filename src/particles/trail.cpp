#include "trail.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kPi = 3.14159265f;

Vector Between(const Vector& a, const Vector& b, float t) { return a + (b - a) * t; }

// A point of the curve that leaves `from` and arrives at `to` in the given directions
Vector OnCurve(float t, const Vector& from, const Vector& to, const Vector& leaving, const Vector& arriving) {
  const float square = t * t, cube = square * t;
  return from * (2 * cube - 3 * square + 1) + to * (3 * square - 2 * cube) + leaving * (cube - 2 * square + t) + arriving * (cube - square);
}

} // namespace

Trail::Trail(const TrailSettings& settings, Chance& chance)
    : m_settings(&settings), m_opacity(settings.opacity),
      m_firstPicture(settings.startsAnywhere ? static_cast<int>(chance.Below(static_cast<std::uint32_t>(settings.pictures))) : 0), m_picture(m_firstPicture) {}

Trail Trail::Along(const TrailSettings& settings, Chance& chance, std::span<const Vector> points) {
  Trail trail(settings, chance);
  for (const Vector& point : points)
    trail.AddPoint(0, {point});
  if (!points.empty())
    trail.AddPoint(0, {points.back()}); // gives the last one its shape
  for (Point& point : trail.m_points)
    point.size = settings.startSize;
  return trail;
}

void Trail::Update(float passed, const Source* source) {
  if (m_isOver)
    return;
  m_time += passed;
  if (source != nullptr)
    AddPoints(*source);
  if (!AgePoints() || (source == nullptr && m_points.size() <= 1)) {
    m_isOver = true;
    return;
  }
  if (m_settings->fades) {
    const auto left = static_cast<float>(m_settings->lifetime - m_time);
    m_isOver = left < 0;
    if (left < m_settings->fadeOut)
      m_opacity = std::clamp(m_settings->opacity * left / m_settings->fadeOut, 0.0f, 1.0f);
  }
  m_picture = static_cast<int>(std::fmod(m_time * m_settings->picturesPerSecond + m_firstPicture, m_settings->pictures));
}

void Trail::AddPoints(const Source& source) {
  if (m_points.empty()) {
    AddPoint(m_time, source);
    return;
  }
  const double passed = (m_time - m_lastSample) * m_settings->samplesPerSecond + 0.5;
  const int count = static_cast<int>(std::min(passed, static_cast<double>(kMostPoints)));
  if (count == 0)
    return;
  Source to = source;
  const Source from = m_points.back().source;
  std::array<Vector, 2> leaving{}, arriving{}; // for the place and the other side
  if (m_settings->isSmooth) {
    if (!m_waiting) {
      m_waiting = source;
      return;
    }
    to = *m_waiting;
    const bool isFirst = m_points.size() == 1;
    const auto directions = [&](const Vector& before, const Vector& last, const Vector& next, const Vector& afterwards, std::size_t i) {
      leaving[i] = isFirst ? next - last : (next - before) * 0.5f;
      arriving[i] = (afterwards - last) * 0.5f;
    };
    directions(m_before, from.place, to.place, source.place, 0);
    if (from.other && to.other && source.other)
      directions(m_otherBefore, *from.other, *to.other, *source.other, 1);
    m_waiting = source;
  }
  m_before = from.place;
  m_otherBefore = from.other.value_or(Vector{});
  const double start = m_lastSample;
  for (int i = 1; i < count; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(count);
    const auto move = [&](const Vector& a, const Vector& b, std::size_t which) {
      return m_settings->isSmooth ? OnCurve(t, a, b, leaving[which], arriving[which]) : Between(a, b, t);
    };
    Source middle{move(from.place, to.place, 0), from.roll + t * (to.roll - from.roll), Between(from.scale, to.scale, t), std::nullopt};
    if (from.other && to.other)
      middle.other = move(*from.other, *to.other, 1);
    AddPoint(start + t * (m_time - start), middle);
  }
  AddPoint(m_time, to);
}

// The point before gets its shape now, because its direction is known only with the next one.
void Trail::AddPoint(double time, const Source& source) {
  m_lastSample = time;
  Point point;
  point.source = source;
  if (!m_points.empty()) {
    if (m_points.size() >= kMostPoints)
      return;
    Point& last = m_points.back();
    const bool isFirst = m_points.size() == 1;
    const Vector way = source.place - last.source.place;
    last.length = Length(way);
    m_length += last.length;
    last.born = time;
    last.size = m_settings->startSize;
    Axes axes{{}, {}, Direction(way, last.direction)};
    Vector other = m_side;
    if (isFirst) { // the axis that is the least along the way
      const Vector size = {std::abs(axes.direction[0]), std::abs(axes.direction[1]), std::abs(axes.direction[2])};
      other = {};
      other[size[0] < size[1] && size[0] < size[2] ? 0 : size[1] < size[2] ? 1 : 2] = 1;
    }
    axes.normal = Direction(Cross(axes.direction, other), {});
    axes.side = Cross(axes.normal, axes.direction);
    if (!isFirst) { // softer corners
      const Vector normalBefore = Cross(last.direction, last.side);
      axes = {(axes.normal + normalBefore) * 0.5f, (axes.side + last.side) * 0.5f, (axes.direction + last.direction) * 0.5f};
    }
    m_side = axes.side;
    ShapePoint(last, axes);
    point.side = axes.side;
    point.direction = axes.direction;
  }
  m_points.push_back(point);
}

void Trail::ShapePoint(Point& point, const Axes& axes) const {
  using Side = TrailSettings::Side;
  if (point.source.other && m_settings->side != Side::Both) {
    point.corners[0] = {};
    point.corners[1] = *point.source.other - point.source.place;
    return;
  }
  const float roll = m_settings->turns ? std::max(point.source.roll, 0.0f) : 0; // the original does not turn it the other way
  const Vector& scale = point.source.scale;
  const float width = m_settings->scales ? scale[0] * scale[2] : 1, height = m_settings->scales ? scale[1] * scale[2] : 1;
  for (int i = 0; i < m_settings->corners; ++i) {
    const float angle = static_cast<float>(i) * 2 * kPi / static_cast<float>(m_settings->corners);
    float x = std::cos(angle), y = std::sin(angle);
    if (m_settings->side != Side::Both) {
      x = i == 0 ? 0 : m_settings->side == Side::Right ? 2 : -2;
      y = 0;
    }
    x *= width;
    y *= height;
    point.corners[static_cast<std::size_t>(i)] =
        axes.normal * (std::cos(roll) * x - std::sin(roll) * y) + axes.side * (std::cos(roll) * y + std::sin(roll) * x);
  }
}

bool Trail::AgePoints() {
  if (m_points.size() <= 1)
    return true;
  const auto age = [this](const Point& point) { return static_cast<float>(m_time - point.born); };
  while (m_points.size() > 1 && age(m_points.front()) > m_settings->partLifetime) {
    m_length -= m_points.front().length;
    m_lostLength += m_points.front().length;
    m_points.pop_front();
  }
  if (m_points.size() <= 1)
    return false;
  for (std::size_t i = 0; i + 1 < m_points.size(); ++i) {
    Point& point = m_points[i];
    point.size = m_settings->startSize + age(point) / m_settings->partLifetime * (m_settings->endSize - m_settings->startSize);
    const float left = m_settings->partLifetime - age(point);
    point.opacity = left < m_settings->partFadeOut ? left / m_settings->partFadeOut : 1;
  }
  return true;
}

void Trail::AddQuads(const Vector& camera, std::vector<Quad>& out) const {
  if (m_isOver || m_points.size() < 3)
    return;
  const auto& settings = *m_settings;
  const std::size_t shaped = m_points.size() - 1;
  const auto corners = static_cast<std::size_t>(settings.corners);
  const bool isTube = settings.shape == TrailSettings::Shape::Tube;

  // The two rings at the ends of a piece
  struct Ring {
    std::array<Quad::Corner, 8> corners;
  };
  float distance = 0;
  const auto makeRing = [&](std::size_t number) {
    const Point& point = m_points[number];
    Ring ring;
    const float part = m_length > 0 ? distance / m_length : 0; // 0: the oldest
    float x = 0;
    switch (settings.stretch) {
    case TrailSettings::Stretch::Whole: x = part * settings.tiles; break;
    case TrailSettings::Stretch::Width: x = (m_lostLength + distance) / settings.textureWidth; break;
    case TrailSettings::Stretch::Pieces: x = static_cast<float>(number) / (static_cast<float>(shaped) * settings.tiles); break;
    }
    Vector side{};
    if (settings.facesCamera) {
      const float size = point.size * (settings.scales ? point.source.scale[0] * point.source.scale[2] : 1);
      side = Direction(Cross(m_points[number + 1].direction, camera - point.source.place), {}) * size;
    }
    for (std::size_t i = 0; i < corners; ++i) {
      Quad::Corner& corner = ring.corners[i];
      corner.place = point.source.place + (settings.facesCamera ? side * (i == 0 ? -1.0f : 1.0f) : point.corners[i] * point.size);
      corner.x = x;
      corner.y = isTube ? static_cast<float>(i) / static_cast<float>(corners) : i >= corners / 2 ? 1 : 0;
      const auto color = [&](std::size_t c) {
        const float oldest = settings.endColors[i][c], newest = settings.startColors[i][c];
        return oldest + part * (newest - oldest);
      };
      for (std::size_t c = 0; c < 3; ++c)
        corner.color[c] = static_cast<std::uint8_t>(settings.usesColors ? std::clamp(color(c), 0.0f, 255.0f) : 255);
      const float opacity = (settings.usesOpacities ? color(3) : 255) * (settings.fades ? m_opacity : 1) * point.opacity;
      corner.color[3] = static_cast<std::uint8_t>(std::clamp(opacity, 0.0f, 255.0f));
    }
    distance += point.length;
    return ring;
  };
  Ring from = makeRing(0);
  for (std::size_t number = 1; number < shaped; ++number) {
    const Ring to = makeRing(number);
    // A tube goes around; a ribbon with more corners is several ribbons through the middle.
    for (std::size_t i = 0; i < (isTube ? corners : corners / 2); ++i) {
      const std::size_t next = isTube ? (i + 1) % corners : i + corners / 2;
      Quad quad{{from.corners[i], to.corners[i], to.corners[next], from.corners[next]}};
      if (isTube && next == 0)
        quad.corners[2].y = quad.corners[3].y = 1;
      out.push_back(quad);
    }
    from = to;
  }
}

} // namespace vexxed
