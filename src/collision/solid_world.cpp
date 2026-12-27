#include "solid_world.hpp"

#include "files/vector.hpp"
#ifdef VEXXED_GAME_CODE
#include "game_code/hit_test.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;
using Face = CollisionMesh::Face;

constexpr float kTiny = 0.001f;
// What could be a better hit is tested even if it seems to be this much too far, because of rounding.
constexpr float kMargin = 0.001f;

struct Ball {
  Vector start, movement;
  float radius;
};

struct Touch {
  float fraction;
  Vector point, normal;
  int edge = -1; // number of the edge of the triangle; none inside of it and at its corners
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

// Only a touch before `limit`, a part of the movement, is of interest.
std::optional<Touch> TouchFace(const CollisionMesh& mesh, const Face& face, const Ball& ball, float limit) {
  const float change = Dot(ball.movement, face.normal);
  if (change >= 0) // first, because it does not need the corners
    return std::nullopt;
  const Vector* const corners[3] = {&mesh.corners[face.corners[0]], &mesh.corners[face.corners[1]], &mesh.corners[face.corners[2]]};
  const float distance = Dot(ball.start - *corners[0], face.normal);
  if (distance < 0 || distance + change >= ball.radius)
    return std::nullopt;
  // The edges and corners cannot be touched before the plane that they are in.
  if (distance + change * limit > ball.radius + kMargin)
    return std::nullopt;
  const float fraction = distance <= ball.radius ? 0 : (ball.radius - distance) / change;
  const Vector point = ball.start + ball.movement * fraction - face.normal * std::min(distance, ball.radius);
  if (IsInsideEdge(point, *corners[0], *corners[1], face.normal) && IsInsideEdge(point, *corners[1], *corners[2], face.normal) &&
      IsInsideEdge(point, *corners[2], *corners[0], face.normal))
    return Touch{fraction, point, face.normal};

  std::optional<Touch> best;
  const auto keepFirst = [&](const Touch& touch, int edge) {
    if (!best || touch.fraction < best->fraction) {
      best = touch;
      best->edge = edge;
    }
  };
  bool testCorner[3] = {};
  for (std::size_t i = 0; i < 3; ++i) {
    const std::size_t next = (i + 1) % 3;
    testCorner[i] = false; // like the game, which forgets here what the edge before found out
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
      keepFirst(*touch, static_cast<int>(i));
  }
  if (best)
    return best;
  for (std::size_t i = 0; i < 3; ++i) {
    if (!testCorner[i] || face.SkipsCorner(i))
      continue;
    if (const auto touch = TouchPoint(ball, *corners[i]))
      keepFirst(*touch, -1);
  }
  return best;
}

// The way of a ball, prepared for the test of many boxes.
class Path {
public:
  explicit Path(const Ball& ball) : m_ball(ball), m_reach(ball.radius) {
    for (std::size_t i = 0; i < 3; ++i)
      m_inverse[i] = ball.movement[i] == 0 ? 0 : 1 / ball.movement[i];
  }

  // Whether the ball could touch the box before `limit`, a part of the movement.
  bool Meets(const Vector& low, const Vector& high, float limit) const {
    float first = 0, last = limit;
    for (std::size_t i = 0; i < 3; ++i) {
      const float from = low[i] - m_reach - m_ball.start[i], to = high[i] + m_reach - m_ball.start[i];
      if (m_ball.movement[i] == 0) {
        if (from > 0 || to < 0)
          return false;
        continue;
      }
      const float a = from * m_inverse[i], b = to * m_inverse[i];
      first = std::max(first, std::min(a, b));
      last = std::min(last, std::max(a, b));
    }
    // A little more, because of rounding
    return first <= last + 0.0001f;
  }

private:
  const Ball& m_ball;
  float m_reach;
  Vector m_inverse;
};

// How far a point is from a triangle, squared: from its inside, or from the nearest edge.
float Distance2(const Vector& point, const Vector& a, const Vector& b, const Vector& c) {
  const Vector corners[3] = {a, b, c};
  const Vector normal = Cross(b - a, c - a);
  const float normal2 = Dot(normal, normal);
  bool isAbove = normal2 > 0;
  float best = std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < 3; ++i) {
    const Vector edge = corners[(i + 1) % 3] - corners[i], way = point - corners[i];
    isAbove = isAbove && Dot(Cross(normal, edge), way) >= 0;
    const float length2 = Dot(edge, edge);
    const Vector rest = way - edge * (length2 > 0 ? std::clamp(Dot(way, edge) / length2, 0.0f, 1.0f) : 0);
    best = std::min(best, Dot(rest, rest));
  }
  const float height = Dot(point - a, normal);
  return isAbove ? height * height / normal2 : best;
}

// Looks for the first hit in the tree of a mesh.
class Search {
public:
  Search(const CollisionMesh& mesh, const Ball& ball) : m_mesh(mesh), m_ball(ball), m_path(ball) {}

  std::optional<Hit> Run() {
    if (!m_mesh.nodes.empty())
      Visit(m_mesh.nodes[0]);
    return m_best;
  }

private:
  void Visit(const CollisionMesh::Node& node) {
    // Not only up to the best hit: of all that the ball touches at the same moment, the game takes the first one of the
    // tree, and a face can be touched outside of the box that has it.
    if (!m_path.Meets(node.low, node.high, 1))
      return;
    for (const std::uint32_t child : node.children) {
      if (m_limit <= 0) // nothing comes before the start
        return;
      Visit(m_mesh.nodes[child]);
    }
    for (std::uint32_t i = 0; i < node.faces && m_limit > 0; ++i) {
      const Face& face = m_mesh.faces[m_mesh.faceLists[node.firstFace + i]];
      const auto touch = TouchFace(m_mesh, face, m_ball, m_limit);
      if (touch && (!m_best || touch->fraction < m_limit)) {
        m_best = Hit{touch->fraction, touch->point, touch->normal, face.normal, &face};
        if (touch->edge >= 0)
          m_best->edge = EdgeOf(m_mesh, face, static_cast<std::size_t>(touch->edge));
        m_limit = touch->fraction;
      }
    }
  }

  const CollisionMesh& m_mesh;
  const Ball& m_ball;
  const Path m_path;
  std::optional<Hit> m_best;
  float m_limit = 1; // the best hit so far, or the whole movement
};

} // namespace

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

Vector EdgeOf(const CollisionMesh& mesh, const Face& face, std::size_t number) {
  return Direction(mesh.corners[face.corners[(number + 1) % 3]] - mesh.corners[face.corners[number]], {});
}

std::optional<Hit> FindHit(const CollisionMesh& mesh, const Vector& start, const Vector& movement, float radius) {
  const Ball ball{start, movement, radius};
  return Search(mesh, ball).Run();
}

std::size_t SolidWorld::AddMesh(CollisionMesh mesh) {
#ifdef VEXXED_GAME_CODE
  m_hitTests.push_back(std::make_shared<GameHitTest>(mesh));
#endif
  m_meshes.push_back(std::move(mesh));
  return m_meshes.size() - 1;
}

std::optional<std::size_t> SolidWorld::Place(std::size_t mesh, const Matrix& place, float friction, std::uint32_t types) {
  const auto inverse = Invert(place);
  if (!inverse || m_meshes[mesh].corners.empty())
    return std::nullopt;
  Object object{mesh, place, *inverse, std::hypot(place[0][0], place[1][0], place[2][0]), friction, types, {}, {}};
  FindBox(object);
  m_objects.push_back(object);
  return m_objects.size() - 1;
}

void SolidWorld::Move(std::size_t number, const Matrix& place) {
  Object& object = m_objects[number];
  const auto inverse = Invert(place);
  if (!inverse) // flat: it can no longer be touched
    return SetSolid(number, false);
  object.place = place;
  object.inverse = *inverse;
  object.scale = std::hypot(place[0][0], place[1][0], place[2][0]);
  FindBox(object);
}

void SolidWorld::FindBox(Object& object) const {
  const auto& corners = m_meshes[object.mesh].corners;
  object.low = object.high = Transform(object.place, corners[0]);
  for (const Vector& corner : corners) {
    const Vector point = Transform(object.place, corner);
    for (std::size_t i = 0; i < 3; ++i) {
      object.low[i] = std::min(object.low[i], point[i]);
      object.high[i] = std::max(object.high[i], point[i]);
    }
  }
}

void SolidWorld::MoveWater(std::size_t object, const Matrix& place) {
  for (Water& water : m_water)
    water.Move(object, place);
}

const Water* SolidWorld::FindWater(const Vector& point) const {
  const auto found = std::find_if(m_water.begin(), m_water.end(), [&](const Water& water) { return water.Contains(point); });
  return found != m_water.end() ? &*found : nullptr;
}

std::optional<Hit> SolidWorld::HitObject(const Object& object, const Vector& start, const Vector& movement, float radius) const {
  // Like the game, this uses the width for objects that are not equally large in all directions.
  const CollisionMesh& mesh = m_meshes[object.mesh];
  const Vector from = Transform(object.inverse, start), way = Rotate(object.inverse, movement);
#ifdef VEXXED_GAME_CODE
  auto hit = m_hitTests[object.mesh]->FindHit(mesh, from, way, radius / object.scale);
#else
  auto hit = vexxed::FindHit(mesh, from, way, radius / object.scale);
#endif
  if (!hit)
    return hit;
  hit->point = Transform(object.place, hit->point);
  hit->normal = Direction(Rotate(object.place, hit->normal), {0, 1, 0});
  hit->surface = Direction(Rotate(object.place, hit->surface), {0, 1, 0});
  hit->edge = Direction(Rotate(object.place, hit->edge), {});
  hit->object = static_cast<std::size_t>(&object - m_objects.data());
  // Like CPlayerObject::SetGround in handlefootspherecollision_13cplayerobjectfrc10ccollisionf.cpp of Vexx Decompiled
  hit->friction = mesh.Friction(*hit->face, object.friction);
  hit->kinds = mesh.Kinds(*hit->face);
  const auto* const material = mesh.MaterialOf(*hit->face);
  hit->types = material != nullptr && material->types != 0 ? material->types : object.types; // SetSourceAndTargetInfo in collision.cpp
  return hit;
}

std::optional<Hit> SolidWorld::FindHit(const Vector& start, const Vector& movement, float radius) const {
  std::optional<Hit> best;
  const Ball ball{start, movement, radius};
  const Path path(ball);
  for (const Object& object : m_objects) {
    if (!object.isSolid || !path.Meets(object.low, object.high, best ? best->fraction : 1))
      continue;
    const auto hit = HitObject(object, start, movement, radius);
    if (hit && (!best || hit->fraction < best->fraction))
      best = hit;
  }
  return best;
}

// HandleGhostCollisions in scene_level_management_suite.cpp of Vexx Decompiled
std::vector<Hit> SolidWorld::FindTouches(const Vector& start, const Vector& movement, float radius) const {
  std::vector<Hit> touches;
  const Ball ball{start, movement, radius};
  const Path path(ball);
  for (const Object& object : m_objects) {
    if (!object.isSolid || !path.Meets(object.low, object.high, 1))
      continue;
    if (const auto hit = HitObject(object, start, movement, radius))
      touches.push_back(*hit);
  }
  return touches;
}

std::optional<Hit> SolidWorld::TouchObject(std::size_t number, const Vector& start, const Vector& movement, float radius) const {
  const Object& object = m_objects[number];
  const Ball ball{start, movement, radius};
  return Path(ball).Meets(object.low, object.high, 1) ? HitObject(object, start, movement, radius) : std::nullopt;
}

// CActor::ClosestPartWhichIntersectsSphere
bool SolidWorld::Overlaps(std::size_t number, const Vector& middle, float radius) const {
  const Object& object = m_objects[number];
  const Ball ball{middle, {}, radius};
  const Path path(ball);
  if (!path.Meets(object.low, object.high, 1))
    return false;
  const CollisionMesh& mesh = m_meshes[object.mesh];
  return std::any_of(mesh.faces.begin(), mesh.faces.end(), [&](const Face& face) {
    const auto corner = [&](std::size_t i) { return Transform(object.place, mesh.corners[face.corners[i]]); };
    return Distance2(middle, corner(0), corner(1), corner(2)) < radius * radius;
  });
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
