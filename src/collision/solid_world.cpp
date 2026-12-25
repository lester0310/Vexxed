#include "solid_world.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

using Vector = std::array<float, 3>;
using Face = CollisionMesh::Face;

constexpr float kTiny = 0.001f;

Vector operator+(const Vector& a, const Vector& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vector operator-(const Vector& a, const Vector& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vector operator*(const Vector& v, float s) { return {v[0] * s, v[1] * s, v[2] * s}; }
float Dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vector Cross(const Vector& a, const Vector& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
// Something of length 0 gets the other direction.
Vector Direction(const Vector& v, const Vector& other) {
  const float length = std::sqrt(Dot(v, v));
  return length > 0 ? v * (1 / length) : other;
}

struct Ball {
  Vector start, movement;
  float radius;
};

struct Touch {
  float fraction;
  Vector point, normal;
};

// The ball meets a point.
std::optional<Touch> TouchPoint(const Ball& ball, const Vector& point) {
  const Vector way = point - ball.start;
  const float along = Dot(way, ball.movement);
  if (along < 0)
    return std::nullopt;
  const float distance2 = Dot(way, way), movement2 = Dot(ball.movement, ball.movement);
  const float radius2 = ball.radius * ball.radius;
  if (distance2 <= radius2)
    return Touch{0, point, distance2 <= kTiny * kTiny ? Vector{1, 0, 0} : Direction(way * -1, {1, 0, 0})};
  if (movement2 <= kTiny * kTiny)
    return std::nullopt;
  const float along2 = along * along / movement2;
  const float inside = radius2 - (distance2 - along2);
  if (inside <= 0)
    return std::nullopt;
  const float distance = std::sqrt(along2) - std::sqrt(inside);
  if (distance < 0 || distance * distance > movement2)
    return std::nullopt;
  const float fraction = distance / std::sqrt(movement2);
  const Vector normal = ball.start + ball.movement * fraction - point;
  if (Dot(ball.movement, normal) >= 0)
    return std::nullopt;
  return Touch{fraction, point, Direction(normal, {1, 0, 0})};
}

struct LineTouch : Touch {
  float place;         // on the edge: 0 at its start, 1 at its end
  bool mayTouchEnds;
};

// The ball does not move, or moves along the line.
std::optional<LineTouch> TouchLineAtStart(const Ball& ball, const Vector& a, const Vector& b) {
  const Vector way = ball.start - a, edge = b - a;
  const float length2 = Dot(edge, edge);
  if (length2 <= kTiny * kTiny) {
    const auto touch = TouchPoint({ball.start, {}, ball.radius}, a);
    return touch ? std::optional(LineTouch{*touch, 0, false}) : std::nullopt;
  }
  const float along = Dot(way, edge);
  const float outside = Dot(way, way) * length2 - along * along;
  if (outside >= ball.radius * ball.radius * length2)
    return std::nullopt;
  const float length = std::sqrt(length2), place = along / length;
  const Vector point = a + edge * (place / length);
  const Vector normal = outside <= kTiny * kTiny * length2 ? Vector{1, 0, 0} : Direction(ball.start - point, {1, 0, 0});
  return LineTouch{{0, point, normal}, place / length, place >= -ball.radius && place <= length + ball.radius};
}

// The ball meets the endless line through a and b.
std::optional<LineTouch> TouchLine(const Ball& ball, const Vector& a, const Vector& b) {
  const Vector& movement = ball.movement;
  Vector edge = b - a;
  const float length = std::sqrt(Dot(edge, edge));
  if (Dot(movement, movement) <= kTiny * kTiny)
    return TouchLineAtStart(ball, a, b);
  if (length <= kTiny) {
    const auto touch = TouchPoint(ball, a);
    return touch ? std::optional(LineTouch{*touch, 0, true}) : std::nullopt;
  }
  edge = edge * (1 / length);
  Vector side = Cross(movement, edge);
  const float side2 = Dot(side, side);
  if (side2 <= 0.0001f * 0.0001f)
    return TouchLineAtStart(ball, a, b);
  side = side * (1 / std::sqrt(side2));
  // In the plane of the movement and the line, the ball is a smaller circle.
  const float offset = Dot(ball.start - a, side);
  if (std::fabs(offset) >= ball.radius)
    return std::nullopt;
  const float reach = std::sqrt(ball.radius * ball.radius - offset * offset);
  const Vector across = Cross(side, edge); // towards the start of the ball
  const Vector start = ball.start - side * offset;
  const float startDistance = Dot(start - a, across);
  const float endDistance = Dot(start + movement - a, across);
  if (endDistance >= reach)
    return std::nullopt;
  if (startDistance <= reach) {
    const Vector point = start - across * startDistance;
    const Vector way = point - ball.start;
    Vector normal = across * Dot(movement, across);
    if (Dot(way, way) > kTiny * kTiny) {
      if (Dot(movement, way) <= 0)
        return std::nullopt;
      normal = way * -1;
    }
    return LineTouch{{0, point, Direction(normal, across)}, Dot(point - a, edge) / length, true};
  }
  const float fraction = (startDistance - reach) / (startDistance - endDistance);
  if (!(fraction < 1))
    return std::nullopt;
  const Vector point = start + movement * fraction - across * reach;
  const Vector way = point - (ball.start + movement * fraction);
  if (Dot(movement, way) <= 0)
    return std::nullopt;
  return LineTouch{{fraction, point, Direction(way * -1, across)}, Dot(point - a, edge) / length, true};
}

// Whether a point in the plane of the face is inside of the edge from a to b, or hardly outside.
bool IsInsideEdge(const Vector& point, const Vector& a, const Vector& b, const Vector& normal) {
  constexpr float kOutside = 0.01f;
  const Vector edge = b - a, way = point - a;
  const float side = Dot(way, Cross(edge, normal));
  if (side <= 0)
    return true;
  if (side * side > Dot(edge, edge) * kOutside * kOutside || Dot(way, edge) < 0)
    return false;
  const Vector end = point - b;
  return Dot(end, edge) <= 0 || Dot(end, end) <= kOutside * kOutside;
}

std::optional<Touch> TouchFace(const CollisionMesh& mesh, const Face& face, const Ball& ball) {
  const Vector* const corners[3] = {&mesh.corners[face.corners[0]], &mesh.corners[face.corners[1]], &mesh.corners[face.corners[2]]};
  const float distance = Dot(ball.start - *corners[0], face.normal);
  const float change = Dot(ball.movement, face.normal);
  if (distance < 0 || change >= 0 || distance + change >= ball.radius)
    return std::nullopt;
  const float fraction = distance <= ball.radius ? 0 : (ball.radius - distance) / change;
  const Vector point = ball.start + ball.movement * fraction - face.normal * std::min(distance, ball.radius);
  if (IsInsideEdge(point, *corners[0], *corners[1], face.normal) && IsInsideEdge(point, *corners[1], *corners[2], face.normal) &&
      IsInsideEdge(point, *corners[2], *corners[0], face.normal))
    return Touch{fraction, point, face.normal};

  std::optional<Touch> best;
  const auto keepFirst = [&](const Touch& touch) {
    if (!best || touch.fraction < best->fraction)
      best = touch;
  };
  bool testCorner[3] = {};
  for (std::size_t i = 0; i < 3; ++i) {
    const std::size_t next = (i + 1) % 3;
    if (face.SkipsEdge(i)) {
      testCorner[i] = testCorner[next] = true;
      continue;
    }
    const auto touch = TouchLine(ball, *corners[i], *corners[next]);
    if (!touch)
      continue;
    if (touch->place < 0)
      testCorner[i] = testCorner[i] || touch->mayTouchEnds;
    else if (touch->place > 1)
      testCorner[next] = testCorner[next] || touch->mayTouchEnds;
    else
      keepFirst(*touch);
  }
  if (best)
    return best;
  for (std::size_t i = 0; i < 3; ++i) {
    if (!testCorner[i] || face.SkipsCorner(i))
      continue;
    if (const auto touch = TouchPoint(ball, *corners[i]))
      keepFirst(*touch);
  }
  return best;
}

// Whether the ball could touch the box on its way.
bool MeetsBox(const Ball& ball, const Vector& low, const Vector& high) {
  float first = 0, last = 1;
  for (std::size_t i = 0; i < 3; ++i) {
    const float from = low[i] - ball.radius - ball.start[i], to = high[i] + ball.radius - ball.start[i];
    if (ball.movement[i] == 0) {
      if (from > 0 || to < 0)
        return false;
      continue;
    }
    const float a = from / ball.movement[i], b = to / ball.movement[i];
    first = std::max(first, std::min(a, b));
    last = std::min(last, std::max(a, b));
  }
  // A little more, because of rounding
  return first <= last + 0.0001f;
}

void Visit(const CollisionMesh& mesh, const CollisionMesh::Node& node, const Ball& ball, std::optional<Hit>& best) {
  if (!MeetsBox(ball, node.low, node.high))
    return;
  for (const std::uint32_t child : node.children)
    Visit(mesh, mesh.nodes[child], ball, best);
  for (std::uint32_t i = 0; i < node.faces; ++i) {
    const Face& face = mesh.faces[mesh.faceLists[node.firstFace + i]];
    const auto touch = TouchFace(mesh, face, ball);
    if (touch && (!best || touch->fraction < best->fraction))
      best = Hit{touch->fraction, touch->point, touch->normal, &face};
  }
}

// Returns nothing if the object is flat.
std::optional<Matrix> Invert(const Matrix& m) {
  const Vector x = {m[0][0], m[1][0], m[2][0]}, y = {m[0][1], m[1][1], m[2][1]}, z = {m[0][2], m[1][2], m[2][2]};
  const float volume = Dot(x, Cross(y, z));
  if (!(std::fabs(volume) > 1e-12f) || !std::isfinite(volume))
    return std::nullopt;
  const Vector rows[3] = {Cross(y, z) * (1 / volume), Cross(z, x) * (1 / volume), Cross(x, y) * (1 / volume)};
  const Vector move = {m[0][3], m[1][3], m[2][3]};
  Matrix out;
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = {rows[i][0], rows[i][1], rows[i][2], -Dot(rows[i], move)};
  return out;
}

} // namespace

std::optional<Hit> FindHit(const CollisionMesh& mesh, const Vector& start, const Vector& movement, float radius) {
  std::optional<Hit> best;
  if (!mesh.nodes.empty())
    Visit(mesh, mesh.nodes[0], {start, movement, radius}, best);
  return best;
}

std::size_t SolidWorld::AddMesh(CollisionMesh mesh) {
  m_meshes.push_back(std::move(mesh));
  return m_meshes.size() - 1;
}

void SolidWorld::Place(std::size_t mesh, const Matrix& place) {
  const auto inverse = Invert(place);
  const auto& corners = m_meshes[mesh].corners;
  if (!inverse || corners.empty())
    return;
  Object object{mesh, place, *inverse, std::hypot(place[0][0], place[1][0], place[2][0]), {}, {}};
  object.low = object.high = Transform(place, corners[0]);
  for (const Vector& corner : corners) {
    const Vector point = Transform(place, corner);
    for (std::size_t i = 0; i < 3; ++i) {
      object.low[i] = std::min(object.low[i], point[i]);
      object.high[i] = std::max(object.high[i], point[i]);
    }
  }
  m_objects.push_back(object);
}

std::optional<Hit> SolidWorld::FindHit(const Vector& start, const Vector& movement, float radius) const {
  std::optional<Hit> best;
  for (const Object& object : m_objects) {
    if (!MeetsBox({start, movement, radius}, object.low, object.high))
      continue;
    // Like the game, this uses the width for objects that are not equally large in all directions.
    auto hit = vexxed::FindHit(m_meshes[object.mesh], Transform(object.inverse, start), Rotate(object.inverse, movement),
                               radius / object.scale);
    if (!hit || (best && hit->fraction >= best->fraction))
      continue;
    hit->point = Transform(object.place, hit->point);
    hit->normal = Direction(Rotate(object.place, hit->normal), {0, 1, 0});
    best = hit;
  }
  return best;
}

Vector SolidWorld::Slide(Vector start, Vector movement, float radius) const {
  constexpr int kMostHits = 5; // in a corner, a ball could go from wall to wall for ever
  constexpr float kGap = 0.002f;
  Vector lastNormal{};
  for (int i = 0; i < kMostHits; ++i) {
    const float length = std::sqrt(Dot(movement, movement));
    if (length < 0.00001f)
      break;
    const auto hit = FindHit(start, movement, radius);
    if (!hit)
      return start + movement;
    start = start + movement * std::max(hit->fraction - kGap / length, 0.0f);
    movement = movement * (1 - hit->fraction);
    movement = movement - hit->normal * Dot(movement, hit->normal);
    // Between two walls there is only one way: along both.
    if (i > 0 && Dot(movement, lastNormal) < 0) {
      const Vector along = Direction(Cross(hit->normal, lastNormal), {});
      movement = along * Dot(movement, along);
    }
    lastNormal = hit->normal;
  }
  return start;
}

} // namespace vexxed
