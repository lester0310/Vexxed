#include "handles.hpp"

#include "files/level.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace vexxed::editor {

using namespace vector_math;

namespace {

constexpr float kRadians = std::numbers::pi_v<float> / 180;
constexpr float kNear = 0.05f;

float DistanceToLine(const Spot& p, const Spot& a, const Spot& b) {
  const float dx = b[0] - a[0], dy = b[1] - a[1];
  const float length = dx * dx + dy * dy;
  const float t = length > 0 ? std::clamp(((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / length, 0.0f, 1.0f) : 0;
  return std::hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy);
}

// How far along the axis the ray comes nearest to it
std::optional<float> AlongAxis(const Ray& ray, const Vector& place, const Vector& axis) {
  const float b = Dot(axis, ray.along), bottom = 1 - b * b;
  if (bottom < 1e-4f) // it looks along the axis
    return std::nullopt;
  const Vector way = place - ray.from;
  return (b * Dot(ray.along, way) - Dot(axis, way)) / bottom;
}

} // namespace

std::optional<Spot> Lens::Project(const Vector& point) const {
  const Vector p = Transform(view, point);
  if (p[2] > -kNear)
    return std::nullopt;
  const float scale = size[1] / 2 / std::tan(fieldOfView / 2 * kRadians) / -p[2];
  return Spot{corner[0] + size[0] / 2 + p[0] * scale, corner[1] + size[1] / 2 - p[1] * scale};
}

Ray Lens::Through(const Spot& spot) const {
  const float scale = std::tan(fieldOfView / 2 * kRadians) / (size[1] / 2);
  const Vector way = {(spot[0] - corner[0] - size[0] / 2) * scale, -(spot[1] - corner[1] - size[1] / 2) * scale, -1};
  Ray ray;
  // The camera only turns and moves, so the way back is the turned matrix.
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t row = 0; row < 3; ++row) {
      ray.along[i] += view[row][i] * way[row];
      ray.from[i] -= view[row][i] * view[row][3];
    }
  }
  ray.along = Direction(ray.along, {0, 0, -1});
  return ray;
}

float Lens::DepthOf(const Vector& point) const { return -Transform(view, point)[2]; }

float Lens::SizeOfPoint(const Vector& place) const {
  return std::max(DepthOf(place), kNear) * std::tan(fieldOfView / 2 * kRadians) / (size[1] / 2);
}

std::optional<float> HitTriangle(const Ray& ray, const Vector& a, const Vector& b, const Vector& c) {
  const Vector ab = b - a, ac = c - a, p = Cross(ray.along, ac);
  const float bottom = Dot(ab, p);
  if (std::fabs(bottom) < 1e-12f)
    return std::nullopt;
  const Vector way = ray.from - a;
  const float u = Dot(way, p) / bottom;
  const Vector q = Cross(way, ab);
  const float v = Dot(ray.along, q) / bottom, t = Dot(ac, q) / bottom;
  if (u < 0 || v < 0 || u + v > 1 || t <= 0)
    return std::nullopt;
  return t;
}

bool HitsBox(const Ray& ray, const Vector& low, const Vector& high, float farthest) {
  float first = 0, last = farthest;
  for (std::size_t i = 0; i < 3; ++i) {
    if (std::fabs(ray.along[i]) < 1e-9f) {
      if (ray.from[i] < low[i] || ray.from[i] > high[i])
        return false;
      continue;
    }
    const float a = (low[i] - ray.from[i]) / ray.along[i], b = (high[i] - ray.from[i]) / ray.along[i];
    first = std::max(first, std::min(a, b));
    last = std::min(last, std::max(a, b));
  }
  return first <= last;
}

std::optional<float> HitPlane(const Ray& ray, const Vector& point, const Vector& normal) {
  const float towards = Dot(ray.along, normal);
  if (std::fabs(towards) < 1e-4f)
    return std::nullopt;
  const float distance = Dot(point - ray.from, normal) / towards;
  return distance > 0 ? std::optional(distance) : std::nullopt;
}

Axes AxesOf(const Vector& degrees) {
  const Matrix turn = PlaceObject({}, degrees, {1, 1, 1});
  Axes out;
  for (std::size_t axis = 0; axis < 3; ++axis)
    out[axis] = {turn[0][axis], turn[1][axis], turn[2][axis]};
  return out;
}

std::vector<Vector> Handles::Circle(const Vector& place, std::size_t axis, float radius) {
  constexpr int kPoints = 48;
  std::vector<Vector> out;
  for (int i = 0; i <= kPoints; ++i) {
    const float turn = static_cast<float>(i) * 2 * std::numbers::pi_v<float> / kPoints;
    Vector point = place;
    point[(axis + 1) % 3] += std::cos(turn) * radius;
    point[(axis + 2) % 3] += std::sin(turn) * radius;
    out.push_back(point);
  }
  return out;
}

Handles::Part Handles::Find(const Lens& lens, Tool tool, const Vector& place, const Spot& mouse, const Axes& axes) {
  constexpr float kReach = 9;
  const auto middle = lens.Project(place);
  if (!middle)
    return Part::None;
  if (tool != Tool::Turn && std::hypot(mouse[0] - (*middle)[0], mouse[1] - (*middle)[1]) < kReach + 2)
    return Part::All;
  const float length = lens.SizeOfPoint(place) * kLength;
  float best = kReach;
  Part found = Part::None;
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const std::vector<Vector> line = tool == Tool::Turn ? Circle(place, axis, length) : std::vector<Vector>{place, place + axes[axis] * length};
    for (std::size_t i = 1; i < line.size(); ++i) {
      const auto a = lens.Project(line[i - 1]), b = lens.Project(line[i]);
      if (!a || !b)
        continue;
      if (const float distance = DistanceToLine(mouse, *a, *b); distance < best) {
        best = distance;
        found = static_cast<Part>(static_cast<int>(Part::X) + static_cast<int>(axis));
      }
    }
  }
  return found;
}

Vector Handles::Pull(const Lens& lens, Tool tool, Part part, const Vector& place, const Spot& from, const Spot& to,
                     const Axes& axes) {
  const Ray before = lens.Through(from), now = lens.Through(to);
  const Vector none = tool == Tool::Scale ? Vector{1, 1, 1} : Vector{};
  if (part == Part::None)
    return none;
  if (part == Part::All) {
    if (tool == Tool::Scale) {
      const float factor = std::max(0.01f, 1 + (to[0] - from[0] + from[1] - to[1]) / (2 * kLength));
      return {factor, factor, factor};
    }
    const Vector normal = {lens.view[2][0], lens.view[2][1], lens.view[2][2]}; // it stays as far away as it is
    const auto a = HitPlane(before, place, normal), b = HitPlane(now, place, normal);
    return a && b ? now.At(*b) - before.At(*a) : none;
  }
  const auto axis = static_cast<std::size_t>(part) - static_cast<std::size_t>(Part::X);
  Vector out = none;
  if (tool == Tool::Turn) {
    const auto a = HitPlane(before, place, kLevelAxes[axis]), b = HitPlane(now, place, kLevelAxes[axis]);
    if (!a || !b)
      return none;
    const Vector first = before.At(*a) - place, second = now.At(*b) - place;
    const auto angle = [&](const Vector& v) { return std::atan2(v[(axis + 2) % 3], v[(axis + 1) % 3]); };
    out[axis] = std::remainder((angle(second) - angle(first)) / kRadians, 360.0f);
    return out;
  }
  const auto a = AlongAxis(before, place, axes[axis]), b = AlongAxis(now, place, axes[axis]);
  if (!a || !b)
    return none;
  if (tool == Tool::Move)
    out[axis] = *b - *a;
  else
    out[axis] = std::fabs(*a) > 1e-5f ? std::max(0.01f, *b / *a) : 1;
  return out;
}

float Snap(float value, float step) { return step > 0 ? std::round(value / step) * step : value; }

Vector TurnDegrees(const Vector& degrees, std::size_t axis, float by) {
  Vector turn{};
  turn[axis] = by;
  Matrix both = Multiply(PlaceObject({}, turn, {1, 1, 1}), PlaceObject({}, degrees, {1, 1, 1}));
  Vector out = DegreesOf(both);
  for (float& one : out)
    one = std::round(one * 1000) / 1000; // without the small errors of the calculation
  return out;
}

} // namespace vexxed::editor
