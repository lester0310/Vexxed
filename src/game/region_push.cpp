#include "region_push.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vexxed {
namespace {

using namespace vector_math;
using Effect = RegionSettings::Effect;
using Axes = std::array<Vector, 3>;

constexpr Axes kLevelAxes = {Vector{1, 0, 0}, Vector{0, 1, 0}, Vector{0, 0, 1}};

void Add(RegionPush& push, Effect effect, const Vector& v, float drag) {
  constexpr float kNewtons = 100;
  switch (effect) {
  case Effect::None: break;
  case Effect::Force: push.force = push.force + v * kNewtons; break;
  case Effect::DragForce: push.dragForce = push.dragForce + v * (kNewtons * drag); break;
  case Effect::Movement: push.movement = push.movement + v; break;
  case Effect::Speed: push.speed = v; break;
  }
}

float Sign(float value) { return value >= 0 ? 1.0f : -1.0f; }
float Power(float strength, float ramp, float distance) { return std::max(distance * ramp + std::fabs(strength), 0.0f); }

Axes AxesOf(const Matrix& place) {
  Axes axes{};
  for (std::size_t i = 0; i < 3; ++i)
    axes[i] = Direction({place[0][i], place[1][i], place[2][i]}, kLevelAxes[i]);
  return axes;
}

Vector Sum(const Axes& axes, const Vector& v) { return axes[0] * v[0] + axes[1] * v[1] + axes[2] * v[2]; }

Vector WithoutAxis(Vector v, std::size_t axis) {
  v[axis] = 0;
  return v;
}

Vector AlongPath(const RegionSettings::Along& settings, const LevelPath& path, const Vector& position) {
  // How far he is, as if the path were straight
  const Vector first = path.Points().front().position, way = path.Points().back().position - first;
  const float length = Length(way);
  if (length <= 0)
    return {};
  const float along = Dot(position - first, way * (1 / length));
  const float place = std::clamp(along / length, 0.0f, 1.0f);
  constexpr float kNear = 0.001f;
  const Vector tangent = Direction(path.Position(std::min(place + kNear, 1 - kNear)) - path.Position(std::max(std::min(place, 1 - kNear) - kNear, 0.0f)), way * (1 / length));
  const Vector onward = tangent * (Sign(settings.strength) * Power(settings.strength, settings.ramp, std::max(along, 0.0f)));
  if (settings.inward == 0 && settings.inwardRamp == 0)
    return onward;
  Vector toPath = path.Position(std::min(place, 1 - kNear)) - position;
  if (settings.isFlat)
    toPath[1] = 0;
  const float distance = Length(toPath);
  if (distance < 0.0001f)
    return onward;
  Vector inward = toPath * (Power(settings.inward, settings.inwardRamp, distance) / distance);
  if (const float back = Dot(inward, tangent); back < 0) // it does not hold him up on his way
    inward = inward - tangent * back;
  return onward + inward * Sign(settings.inward);
}

} // namespace

void AddPush(RegionPush& push, const RegionSettings& region, const Matrix& place, const LevelPath* path, const Vector& position) {
  if (region.density <= 0) // the drag of water belongs to swimming
    push.drag += std::max(region.drag, 0.0f);
  const Axes axes = AxesOf(place);
  const Vector way = position - Vector{place[0][3], place[1][3], place[2][3]};
  const Vector local = {Dot(way, axes[0]), Dot(way, axes[1]), Dot(way, axes[2])};
  if (region.linear.effect != Effect::None)
    Add(push, region.linear.effect, region.linear.isRelative ? Sum(axes, region.linear.strength) : region.linear.strength, region.drag);
  // The original does not turn the results of the next two back into the axes of the level. So in a region that is turned they point elsewhere.
  if (region.point.effect != Effect::None)
    Add(push, region.point.effect, Direction(local, {}) * (-Sign(region.point.strength) * Power(region.point.strength, region.point.ramp, Length(local))), region.drag);
  if (region.axial.effect != Effect::None) {
    Vector sum{};
    for (std::size_t i = 0; i < 3; ++i) {
      const Vector away = WithoutAxis(region.axial.isRelative ? local : way, i);
      sum = sum - Direction(away, {}) * (Sign(region.axial.strength[i]) * Power(region.axial.strength[i], region.axial.ramp[i], Length(away)));
    }
    Add(push, region.axial.effect, sum, region.drag);
  }
  if (region.planar.effect != Effect::None) {
    const Vector& from = region.planar.isRelative ? local : way;
    Vector sum{};
    for (std::size_t i = 0; i < 3; ++i)
      sum[i] = -Sign(from[i]) * Sign(region.planar.strength[i]) * Power(region.planar.strength[i], region.planar.ramp[i], std::fabs(from[i]));
    Add(push, region.planar.effect, region.planar.isRelative ? Sum(axes, sum) : sum, region.drag);
  }
  if (region.circular.effect != Effect::None) {
    const Axes& around = region.circular.isRelative ? axes : kLevelAxes;
    Vector sum{};
    for (std::size_t i = 0; i < 3; ++i) {
      const Vector away = WithoutAxis(region.circular.isRelative ? local : way, i);
      const float distance = Length(away);
      if (distance > 0)
        sum = sum + Cross(around[i], away) * (Sign(region.circular.strength[i]) * Power(region.circular.strength[i], region.circular.ramp[i], distance) / distance);
    }
    Add(push, region.circular.effect, sum, region.drag);
  }
  if (region.path.effect != Effect::None && path)
    Add(push, region.path.effect, AlongPath(region.path, *path, position), region.drag);
}

} // namespace vexxed
