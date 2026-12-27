#include "emitter_shape.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

constexpr float kPi = 3.14159265f;
using Shape = ParticleEmitter::Shape;

struct Spot {
  Vector place{};
  Matrix turn = kNoChange; // with alignToShape
};

// How often a piece fits into a length, at least `least` times
std::uint32_t Fit(float length, float piece, std::uint32_t least = 1) {
  const float count = piece > 0 ? length / piece : 0;
  return count > static_cast<float>(least) ? static_cast<std::uint32_t>(std::min(count, 1e6f)) : least;
}
float At(std::uint32_t index) { return static_cast<float>(index); }

// The direction of something on a round shape: `tilt` away from upright, then around the shape. The angle goes from x to z for the
// place, but from x to -z for the direction. So the original does it.
Spot Round(float radius, float height, float angle, float tilt, bool aligned) {
  if (!aligned)
    return {{radius * std::cos(angle), height, radius * std::sin(angle)}, kNoChange};
  const Matrix around = AroundY(angle);
  return {Rotate(around, {radius, height, 0}), Multiply(around, AroundZ(tilt))};
}

Spot OnBall(float radius, float down, float around, bool aligned) {
  if (aligned) {
    const Matrix turn = Multiply(AroundY(around), AroundX(down));
    return {Rotate(turn, {0, radius, 0}), turn};
  }
  const float side = radius * std::sin(down);
  return {{side * std::sin(around), radius * std::cos(down), side * std::cos(around)}, kNoChange};
}

// ShapeSphere and ShapeSphereEdge: chosen points of a whole ball turn once more
Spot TurnedBall(const Spot& spot, const ParticleEmitter& emitter, Chance& chance) {
  if (!emitter.alignToShape || !emitter.randomPoints || std::abs(emitter.shapeSize[1] - 2 * kPi) >= 0.0001f)
    return spot;
  const Matrix turn = AroundX(chance.Between(0, kPi));
  return {Rotate(turn, spot.place), Multiply(turn, spot.turn)};
}

bool IsPole(float angle) { return std::abs(angle) < 0.0001f || std::abs(std::abs(angle) - kPi) < 0.0001f; }

// The edge of a ball, divided into rings from one end to the other
Spot BallEdgePoint(float radius, float arc, std::uint32_t points, std::uint32_t index, bool aligned) {
  const float whole = std::sqrt(At(points) * (4 * kPi / std::max(arc, 0.0001f)));
  std::uint32_t inRing = Fit(whole, 1);
  const std::uint32_t rings = std::max(points / inRing, 1u);
  const float step = arc / 2 / At(rings);
  float down = -arc / 2;
  for (std::uint32_t ring = 0;; ++ring) {
    const std::uint32_t here = IsPole(down) ? 1 : inRing;
    if (index < here || ring > points)
      return OnBall(radius, down, At(index) * 2 * kPi / At(inRing), aligned);
    index -= here;
    inRing = Fit(std::abs(std::sin(down)) * whole, 1);
    if (ring < rings)
      down += step;
  }
}

Spot BallPoint(float radius, float arc, std::uint32_t points, std::uint32_t index, bool aligned) {
  const float piece = std::cbrt(radius * radius * radius * (2.0f / 3) * arc / At(points));
  const float angle = std::max(std::atan2(piece, radius / 2), 0.001f);
  const std::uint32_t rings = Fit(arc / 2, angle), inRing = Fit(2 * kPi, angle);
  for (;; radius -= piece) {
    for (std::uint32_t ring = 0; ring <= rings; ++ring) {
      const float down = -arc / 2 + At(ring) * (arc / 2 / At(rings));
      const std::uint32_t here = IsPole(down) ? 1 : inRing;
      if (index < here)
        return OnBall(radius, down, At(index) * 2 * kPi / At(inRing), aligned);
      index -= here;
    }
  }
}

Vector BoxEdgePoint(const Vector& size, std::uint32_t points, std::uint32_t index) {
  const float piece = std::sqrt((size[2] * (size[0] + size[1]) + size[0] * size[1]) * 2 / At(points));
  const float step = size[0] / At(Fit(size[0], piece, 2) - 1);
  // Two sides for each pair of directions; the third number is the direction in which they are apart
  constexpr std::size_t kPairs[3][3] = {{0, 2, 1}, {1, 2, 0}, {0, 1, 2}};
  Vector out{};
  for (const auto& [a, b, apart] : kPairs) {
    const std::uint32_t inA = Fit(size[a], piece, 2), inB = Fit(size[b], piece, 2);
    for (const float side : {-0.5f, 0.5f}) {
      out[a] = -size[a] / 2 + At(index % inA) * step;
      out[b] = -size[b] / 2 + At(index / inA % inB) * step;
      out[apart] = size[apart] * side;
      if (index < inA * inB)
        return out;
      index -= inA * inB;
    }
  }
  return out;
}

// A point between the middle of a shape with straight sides and one of the sides, or on the side
Vector StraightSide(float radius, float angle, bool edge, Chance& chance) {
  float a = chance.Unit(), b = edge ? 1 - a : chance.Unit();
  if (a + b > 1 && !edge) {
    a = 1 - a;
    b = 1 - b;
  }
  return {radius * a + radius * std::cos(angle) * b, 0, radius * std::sin(angle) * b};
}

Spot Find(const ParticleEmitter& emitter, std::uint32_t number, Chance& chance) {
  const auto& size = emitter.shapeSize;
  const Vector box = {size[0], size[1], size[2]};
  const bool aligned = emitter.alignToShape;
  const auto points = static_cast<std::uint32_t>(std::max(emitter.points, 0));
  const std::uint32_t index = points == 0 ? 0 : emitter.randomPoints ? chance.Below(points) : number % points;
  const auto anywhere = [&] { return chance.Between(-0.5f, 0.5f); };
  // Most are near the outside of a round shape
  const auto outwards = [&] { const float u = chance.Unit(); return 1 - u * u; };
  // Round shapes: radius, angle, height, and for Conic the radius at the top
  const float radius = size[0], arc = size[1], height = size[2];
  const float randomAngle = points == 0 ? chance.Around(arc / 2) : 0;

  switch (emitter.shape) {
  case Shape::Point:
    return {};
  case Shape::Line:
    return {{points == 0 ? chance.Unit() * size[0] : points == 1 ? 0 : size[0] * At(index) / At(points - 1), 0, 0}};
  case Shape::Rectangle: {
    if (points == 0)
      return {{anywhere() * size[0], 0, anywhere() * size[2]}};
    const float piece = std::sqrt(size[0] * size[2] / At(points));
    const std::uint32_t inX = Fit(size[0], piece), inZ = Fit(size[2], piece);
    return {{-size[0] / 2 + At(index % inX) * size[0] / At(std::max(inX - 1, 1u)), 0,
             -size[2] / 2 + At(std::min(index / inX, inZ - 1)) * size[2] / At(std::max(inZ - 1, 1u))}};
  }
  case Shape::RectangleEdge: {
    const float x = size[0], z = size[2];
    float way = (x + z) * 2 * (points == 0 ? chance.Unit() : At(index) / At(points));
    Vector place{};
    if (way < x)
      place = {way, 0, 0};
    else if (way < x + z)
      place = {x, 0, way - x};
    else if (way < x + z + x)
      place = {x + z + x - way, 0, z};
    else
      place = {0, 0, (x + z) * 2 - way};
    place[0] -= x / 2;
    place[2] -= z / 2;
    return {place, Multiply(AroundY(std::atan2(place[0] - x / 2, place[2] - z / 2)), AroundX(kPi / 2))};
  }
  case Shape::Triangle:
  case Shape::TriangleEdge:
  case Shape::TriangleCenter: {
    // Corners: the middle, (size 0, 0) and (size 1, size 2)
    float a = chance.Unit(), b = chance.Unit();
    if (emitter.shape == Shape::TriangleCenter)
      a = b = 1.0f / 3;
    else if (emitter.shape == Shape::TriangleEdge) {
      const std::uint32_t side = chance.Below(3);
      b = side == 0 ? 0 : side == 1 ? 1 - a : b;
      a = side == 2 ? 0 : a;
    } else if (a + b > 1) {
      a = 1 - a;
      b = 1 - b;
    }
    return {{size[0] * a + size[1] * b, 0, size[2] * b}};
  }
  case Shape::Circle: { // `height` is the inner radius
    if (points == 0)
      return Round((radius - height) * outwards() + height, 0, randomAngle, -kPi / 2, aligned);
    const float piece = std::max(std::sqrt((radius + height) * (radius - height) * (arc / 2) / At(points)), 0.0001f);
    const std::uint32_t rings = Fit(radius - height + piece / 2, piece), inRing = std::max(points / rings, 1u);
    return Round(radius - piece * At(index / inRing), 0, At(index % inRing) * arc / At(inRing) - kPi / 2, -kPi / 2, aligned);
  }
  case Shape::Cylinder:
  case Shape::CylinderEdge: {
    const bool full = emitter.shape == Shape::Cylinder;
    if (points == 0) {
      const float up = height * chance.Unit();
      return Round(full ? radius * outwards() : radius, up, randomAngle, -kPi / 2, aligned);
    }
    const float piece = full ? std::cbrt(radius * radius * height * arc / 2 / At(points)) : std::sqrt(radius * height * arc / At(points));
    const std::uint32_t inRing = Fit(arc * (full ? radius / 2 : radius) + piece / 2, piece), high = Fit(height + piece / 2, piece, 2);
    const std::uint32_t layers = std::max(points / (inRing * high), 1u);
    const std::uint32_t layer = full ? index / (inRing * high) : 0;
    return Round(radius - At(layer) * radius / At(layers), At(index / inRing % high) * height / At(high - 1),
                 At(index % inRing) * arc / At(inRing) - kPi / 2, -kPi / 2, aligned);
  }
  case Shape::Cone:
  case Shape::ConeEdge: {
    const float u = chance.Unit();
    const float here = radius * (1 - u * u);
    return Round(emitter.shape == Shape::Cone ? here * outwards() : here, height * u * u, chance.Around(arc / 2),
                 -std::atan2(height, radius), aligned);
  }
  case Shape::Conic:
  case Shape::ConicEdge: {
    const float top = size[3];
    const float ratio = radius > 0 || top > 0 ? std::min(radius, top) / std::max(radius, top) : 1;
    float part = std::pow(chance.Unit(), 2 - ratio);
    if (top > radius)
      part = 1 - part;
    const float here = radius - part * (radius - top);
    return Round(emitter.shape == Shape::Conic ? here * outwards() : here, height * part, chance.Around(arc / 2),
                 -std::atan2(height, radius - top), aligned);
  }
  case Shape::Enagon:
  case Shape::EnagonEdge:
  case Shape::Pyramid:
  case Shape::PyramidEdge: {
    const bool pyramid = emitter.shape == Shape::Pyramid || emitter.shape == Shape::PyramidEdge;
    const bool edge = emitter.shape == Shape::EnagonEdge || emitter.shape == Shape::PyramidEdge;
    const auto sides = static_cast<std::uint32_t>(std::clamp(size[3], 1.0f, 1000.0f));
    const float angle = arc / At(sides), u = chance.Unit();
    const float part = pyramid ? u * u : u;
    Vector place = StraightSide(pyramid ? radius * (1 - part) : radius, angle, edge, chance);
    place[1] = height * part;
    const float tilt = pyramid ? chance.Between(0, edge ? kPi / 2 : kPi) : kPi / 2;
    const Matrix around = AroundY(At(chance.Below(sides)) * angle);
    return {Rotate(around, place), Multiply(around, Multiply(AroundY(-std::atan2(place[2], place[0])), AroundZ(-tilt)))};
  }
  case Shape::Ball:
    if (points > 0)
      return TurnedBall(BallPoint(radius, arc, points, index, aligned), emitter, chance);
    {
      const float u = chance.Unit();
      return TurnedBall(OnBall(radius * (1 - u * u * u), randomAngle, chance.Between(0, kPi), aligned), emitter, chance);
    }
  case Shape::BallEdge:
    return TurnedBall(points > 0 ? BallEdgePoint(radius, arc, points, index, aligned) : OnBall(radius, randomAngle, chance.Between(0, kPi), aligned), emitter, chance);
  case Shape::Box:
  case Shape::BoxEdge: {
    Spot spot;
    if (points == 0) {
      spot.place = {anywhere() * box[0], anywhere() * box[1], anywhere() * box[2]};
      if (emitter.shape == Shape::BoxEdge) {
        const std::size_t side = chance.Below(3);
        spot.place[side] = box[side] * (chance.Below(2) != 0 ? 0.5f : -0.5f);
      }
    } else if (emitter.shape == Shape::BoxEdge) {
      spot.place = BoxEdgePoint(box, points, index);
    } else {
      const float piece = std::cbrt(box[0] * box[1] * box[2] / At(points));
      const std::uint32_t inX = Fit(box[0], piece, 2), inY = Fit(box[1], piece), inZ = Fit(box[2], piece);
      const float step = box[0] / At(inX - 1);
      spot.place = {-box[0] / 2 + At(index % inX) * step, -box[1] / 2 + At(std::min(index / (inX * inZ), inY - 1)) * step,
                    -box[2] / 2 + At(index / inX % inZ) * step};
    }
    if (aligned)
      spot.turn = Multiply(AroundY(chance.Between(0, kPi)), AroundX(chance.Between(0, 2 * kPi)));
    return spot;
  }
  }
  return {};
}

} // namespace

Matrix AroundX(float angle) {
  const float s = std::sin(angle), c = std::cos(angle);
  return {{{1, 0, 0, 0}, {0, c, -s, 0}, {0, s, c, 0}}};
}
Matrix AroundY(float angle) {
  const float s = std::sin(angle), c = std::cos(angle);
  return {{{c, 0, s, 0}, {0, 1, 0, 0}, {-s, 0, c, 0}}};
}
Matrix AroundZ(float angle) {
  const float s = std::sin(angle), c = std::cos(angle);
  return {{{c, -s, 0, 0}, {s, c, 0, 0}, {0, 0, 1, 0}}};
}
Matrix Turned(const Vector& angles) { return Multiply(AroundY(angles[1]), Multiply(AroundX(angles[0]), AroundZ(angles[2]))); }

Matrix PlaceOnShape(const ParticleEmitter& emitter, std::uint32_t number, Chance& chance) {
  const Spot spot = Find(emitter, number, chance);
  Matrix out = emitter.alignToShape ? spot.turn : kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    out[i][3] = std::isfinite(spot.place[i]) ? spot.place[i] : 0;
  return out;
}

} // namespace vexxed
