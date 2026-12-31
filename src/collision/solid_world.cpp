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

const Face kNoFace{{}, {0, 1, 0}, 0};

// CSphereCollisionPart::FindCollision: a ball that moves towards the middle of the other one
std::optional<Hit> HitBall(const CollisionMesh::Shape& shape, const Ball& ball) {
  const float radius = shape.half[0];
  const auto touch = TouchPoint({ball.start, ball.movement, ball.radius + radius}, {});
  if (!touch || (Dot(ball.movement, ball.movement) > 0 && Dot(ball.movement, ball.start) >= -0.0001f))
    return std::nullopt;
  return Hit{touch->fraction, touch->normal * radius, touch->normal, touch->normal, &kNoFace};
}

// Intersection::MovingSphereCollidesWithAxisAlignedBoxFaceX, ...Y and ...Z: the side of the box that looks along `axis`, where `way`
// is 1 or -1. The box is around the origin. Its edges and corners have the direction of the side, too.
std::optional<Hit> HitSide(const Vector& half, const Ball& ball, std::size_t axis, float way) {
  const float before = ball.start[axis] * way - half[axis], speed = ball.movement[axis] * way;
  if (speed >= 0 || before < 0 || before + speed >= ball.radius)
    return std::nullopt;
  Vector normal{};
  normal[axis] = way;
  const float fraction = before <= ball.radius ? 0 : (ball.radius - before) / speed;
  Vector place = ball.start + ball.movement * fraction;
  place[axis] = half[axis] * way;
  const std::size_t sides[] = {(axis + 1) % 3, (axis + 2) % 3};
  const auto outside = [&](std::size_t side) { return std::fabs(place[side]) - half[side]; };
  if (outside(sides[0]) <= 0 && outside(sides[1]) <= 0)
    return Hit{fraction, place, normal, normal, &kNoFace};
  if (outside(sides[0]) > ball.radius || outside(sides[1]) > ball.radius)
    return std::nullopt;
  // The two nearest edges. The original has a mistake at the top and the bottom: at -z it tests the edge at +z, so nobody stands on that edge.
  const std::size_t second = axis == 1 ? 0 : axis == 2 ? 1 : 2, first = 3 - axis - second;
  for (const std::size_t side : {first, second}) {
    const std::size_t along = 3 - axis - side;
    Vector from = place, to;
    from[side] = place[side] < 0 && !(axis == 1 && side == 2) ? -half[side] : half[side];
    from[along] = -half[along];
    to = from;
    to[along] = half[along];
    const auto line = TouchLine(ball, from, to);
    if (!line)
      continue;
    std::optional<Touch> touch = *line;
    if (line->place < 0 || line->place > 1)
      touch = line->mayTouchEnds ? TouchPoint(ball, line->place < 0 ? from : to) : std::nullopt;
    if (touch)
      return Hit{touch->fraction, touch->point, normal, normal, &kNoFace};
  }
  return std::nullopt;
}

// CBoxCollisionPart::FindCollision: the first of x, y and z that is hit counts, not the nearest.
std::optional<Hit> HitBox(const CollisionMesh::Shape& shape, Ball ball) {
  if (ball.radius == 0)
    ball.radius = 0.01f;
  for (std::size_t axis = 0; axis < 3; ++axis)
    if (ball.movement[axis] != 0)
      if (const auto hit = HitSide(shape.half, ball, axis, ball.movement[axis] < 0 ? 1.0f : -1.0f))
        return hit;
  return std::nullopt;
}

} // namespace

std::optional<Hit> FindHit(const CollisionMesh::Shape& shape, const Vector& start, const Vector& movement, float radius) {
  const Ball ball{start - shape.middle, movement, radius};
  auto hit = shape.kind == CollisionMesh::Shape::Kind::Ball ? HitBall(shape, ball) : HitBox(shape, ball);
  if (hit)
    hit->point = hit->point + shape.middle;
  return hit;
}

// SignedDistanceToBoundary of CBoxCollisionPart and CSphereCollisionPart
float DistanceTo(const CollisionMesh::Shape& shape, const Vector& point) {
  const Vector way = point - shape.middle;
  if (shape.kind == CollisionMesh::Shape::Kind::Ball)
    return std::sqrt(Dot(way, way)) - shape.half[0];
  Vector outside;
  float deepest = std::numeric_limits<float>::lowest();
  for (std::size_t i = 0; i < 3; ++i) {
    const float distance = std::fabs(way[i]) - shape.half[i];
    deepest = std::max(deepest, distance);
    outside[i] = std::max(distance, 0.0f);
  }
  return deepest <= 0 ? deepest : std::sqrt(Dot(outside, outside));
}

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
  m_hitTests.push_back(mesh.nodes.empty() ? nullptr : std::make_shared<GameHitTest>(mesh));
#endif
  m_meshes.push_back(std::move(mesh));
  return m_meshes.size() - 1;
}

static std::array<float, 3> ScalesOf(const Matrix& place) {
  return {std::hypot(place[0][0], place[1][0], place[2][0]), std::hypot(place[0][1], place[1][1], place[2][1]), std::hypot(place[0][2], place[1][2], place[2][2])};
}

std::optional<std::size_t> SolidWorld::Place(std::size_t mesh, const Matrix& place, float friction, std::uint32_t types) {
  const auto inverse = Invert(place);
  const auto& shapes = m_meshes[mesh].shapes;
  if (!inverse || (m_meshes[mesh].corners.empty() && shapes.empty()))
    return std::nullopt;
  Object object{mesh, place, *inverse, std::hypot(place[0][0], place[1][0], place[2][0]), friction, types, {}, {}};
  object.scales = ScalesOf(place);
  if (std::any_of(shapes.begin(), shapes.end(), [](const auto& shape) { return shape.bone >= 0; }))
    for (const auto& shape : shapes)
      object.bones.emplace_back(kNoChange, shape.bone < 0 ? std::optional(kNoChange) : std::nullopt);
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
  object.scales = ScalesOf(place);
  FindBox(object);
}

void SolidWorld::Pose(std::size_t number, const std::vector<Matrix>& bones) {
  Object& object = m_objects[number];
  const auto& shapes = m_meshes[object.mesh].shapes;
  for (std::size_t i = 0; i < object.bones.size(); ++i)
    if (const int bone = shapes[i].bone; bone >= 0 && static_cast<std::size_t>(bone) < bones.size())
      object.bones[i] = {bones[static_cast<std::size_t>(bone)], Invert(bones[static_cast<std::size_t>(bone)])};
  FindBox(object);
}

void SolidWorld::FindBox(Object& object) const {
  constexpr float kFar = std::numeric_limits<float>::max();
  object.low = {kFar, kFar, kFar};
  object.high = {-kFar, -kFar, -kFar};
  const auto add = [&](const Vector& corner) {
    const Vector point = Transform(object.place, corner);
    for (std::size_t i = 0; i < 3; ++i) {
      object.low[i] = std::min(object.low[i], point[i]);
      object.high[i] = std::max(object.high[i], point[i]);
    }
  };
  const CollisionMesh& mesh = m_meshes[object.mesh];
  std::for_each(mesh.corners.begin(), mesh.corners.end(), add);
  for (std::size_t i = 0; i < mesh.shapes.size(); ++i) {
    if (!object.bones.empty() && !object.bones[i].second)
      continue;
    for (int corner = 0; corner < 8; ++corner) {
      Vector point = mesh.shapes[i].middle;
      for (std::size_t axis = 0; axis < 3; ++axis)
        point[axis] += (corner >> axis & 1) != 0 ? mesh.shapes[i].half[axis] : -mesh.shapes[i].half[axis];
      add(object.bones.empty() ? point : Transform(object.bones[i].first, point));
    }
  }
}

void Pole::Put(const Matrix& place) {
  middle = {place[0][3], place[1][3], place[2][3]};
  half = std::hypot(place[0][1], place[1][1], place[2][1]) / 2;
  yaw = std::atan2(place[0][2], place[2][2]);
}

void SolidWorld::MovePole(std::size_t object, const Matrix& place) {
  for (Pole& pole : m_poles)
    if (pole.object == object)
      pole.Put(place);
}

void SolidWorld::SetPole(std::size_t object, bool isActive) {
  for (Pole& pole : m_poles)
    if (pole.object == object)
      pole.isActive = isActive;
}

void SolidWorld::MoveWater(std::size_t object, const Matrix& place) {
  for (Water& water : m_water)
    water.Move(object, place);
}

const Water* SolidWorld::FindWater(const Vector& point) const {
  const auto found = std::find_if(m_water.begin(), m_water.end(), [&](const Water& water) { return water.Contains(point); });
  return found != m_water.end() ? &*found : nullptr;
}

std::optional<Hit> SolidWorld::HitObject(const Object& object, const Vector& start, const Vector& movement, float radius, bool alsoFelt) const {
  // Like the game, this uses the width for objects that are not equally large in all directions.
  const CollisionMesh& mesh = m_meshes[object.mesh];
  const Vector from = Transform(object.inverse, start), way = Rotate(object.inverse, movement);
#ifdef VEXXED_GAME_CODE
  const auto& test = m_hitTests[object.mesh];
  auto hit = test ? test->FindHit(mesh, from, way, radius / object.scale) : std::nullopt;
#else
  auto hit = vexxed::FindHit(mesh, from, way, radius / object.scale);
#endif
  // CCollisionGeometry::FindClosestBlockingCollisionFromSphere
  for (std::size_t i = 0; i < mesh.shapes.size(); ++i) {
    const auto& shape = mesh.shapes[i];
    if (!shape.isSolid && !alsoFelt)
      continue;
    std::optional<Hit> other;
    if (shape.bone < 0) {
      other = vexxed::FindHit(shape, from, way, radius / object.scale);
    } else if (const auto& [bone, back] = object.bones[i]; back) {
      other = vexxed::FindHit(shape, Transform(*back, from), Rotate(*back, way), radius / object.scale);
      if (other) {
        other->point = Transform(bone, other->point);
        other->normal = other->surface = Direction(Rotate(bone, other->normal), {0, 1, 0});
      }
    }
    if (other && (!hit || other->fraction < hit->fraction))
      hit = other;
  }
  if (!hit)
    return hit;
  hit->point = Transform(object.place, hit->point);
  // CActor::GetUnscaledWorldDirection: only turned. An object that is wider than high keeps the directions of its own faces.
  const auto turned = [&](const Vector& way) {
    return Direction(Rotate(object.place, {way[0] / object.scales[0], way[1] / object.scales[1], way[2] / object.scales[2]}), {0, 1, 0});
  };
  hit->normal = turned(hit->normal);
  hit->surface = turned(hit->surface);
  hit->edge = Direction(Rotate(object.place, hit->edge), {});
  hit->object = static_cast<std::size_t>(&object - m_objects.data());
  // Like CPlayerObject::SetGround in handlefootspherecollision_13cplayerobjectfrc10ccollisionf.cpp of Vexx Decompiled
  hit->friction = mesh.Friction(*hit->face, object.friction);
  hit->isPushable = object.isPushable;
  hit->kinds = mesh.Kinds(*hit->face);
  const auto* const material = mesh.MaterialOf(*hit->face);
  hit->material = material;
  hit->types = material != nullptr && material->types != 0 ? material->types : object.types; // SetSourceAndTargetInfo in collision.cpp
  return hit;
}

std::optional<Hit> SolidWorld::FindHit(const Vector& start, const Vector& movement, float radius, std::size_t except) const {
  std::optional<Hit> best;
  const Ball ball{start, movement, radius};
  const Path path(ball);
  for (const Object& object : m_objects) {
    if (!object.isSolid || &object - m_objects.data() == static_cast<std::ptrdiff_t>(except) || !path.Meets(object.low, object.high, best ? best->fraction : 1))
      continue;
    const auto hit = HitObject(object, start, movement, radius, false);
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
    if (const auto hit = HitObject(object, start, movement, radius, false))
      touches.push_back(*hit);
  }
  return touches;
}

std::optional<Hit> SolidWorld::TouchObject(std::size_t number, const Vector& start, const Vector& movement, float radius) const {
  const Object& object = m_objects[number];
  const Ball ball{start, movement, radius};
  return Path(ball).Meets(object.low, object.high, 1) ? HitObject(object, start, movement, radius, true) : std::nullopt;
}

// CActor::ClosestPartWhichIntersectsSphere
bool SolidWorld::Overlaps(std::size_t number, const Vector& middle, float radius) const {
  const Object& object = m_objects[number];
  const Ball ball{middle, {}, radius};
  const Path path(ball);
  if (!path.Meets(object.low, object.high, 1))
    return false;
  const CollisionMesh& mesh = m_meshes[object.mesh];
  const Vector inside = Transform(object.inverse, middle);
  for (std::size_t i = 0; i < mesh.shapes.size(); ++i)
    if ((object.bones.empty() || object.bones[i].second) &&
        DistanceTo(mesh.shapes[i], object.bones.empty() ? inside : Transform(*object.bones[i].second, inside)) < radius / object.scale)
      return true;
  return std::any_of(mesh.faces.begin(), mesh.faces.end(), [&](const Face& face) {
    const auto corner = [&](std::size_t i) { return Transform(object.place, mesh.corners[face.corners[i]]); };
    return Distance2(middle, corner(0), corner(1), corner(2)) < radius * radius;
  });
}

Vector BouncedMovement(const Hit& hit, const Vector& movement) {
  const Vector left = movement * (1.0f - hit.fraction);
  return left - hit.normal * (2.0f * Dot(left, hit.normal));
}

float SignedDistanceToCylinder(const Vector& point, const Vector& size) {
  if (size[0] != size[2])
    return 0.0f;
  const float radius = size[0] * 0.5f;
  const float above = point[1] - size[1] * 0.5f;
  const float below = -point[1] - size[1] * 0.5f;
  const float outside = std::hypot(point[0], point[2]) - radius;
  if (outside <= 0.0f) {
    if (above >= 0.0f)
      return std::min(above, -outside);
    if (below >= 0.0f)
      return std::min(below, -outside);
    return -std::min({-above, -below, -outside});
  }
  if (above >= 0.0f)
    return std::hypot(above, outside);
  if (below >= 0.0f)
    return std::hypot(below, outside);
  return outside;
}

namespace {

float SignedDistanceToFaces(const CollisionMesh& mesh, const Vector& point, std::uint32_t first, std::uint32_t count, float maxDist) {
  float absMax = std::fabs(maxDist);
  for (std::uint32_t i = 0; i < count; ++i) {
    const Face& face = mesh.faces[mesh.faceLists.empty() ? i : mesh.faceLists[first + i]];
    const Vector& v0 = mesh.corners[face.corners[0]];
    const float dist = Dot(point - v0, face.normal);
    if (std::fabs(dist) >= absMax)
      continue;
    const Vector proj = point - face.normal * dist;
    int outsideEdge = -1;
    for (std::size_t j = 0; j < 3; ++j) {
      const Vector& e0 = mesh.corners[face.corners[j]];
      const Vector& e1 = mesh.corners[face.corners[(j + 1) % 3]];
      const Vector toPt = proj - e0, edge = e1 - e0;
      const float side = Dot(toPt, Cross(edge, face.normal));
      if (side > 0.0f) {
        outsideEdge = static_cast<int>(j);
        const float edgeDot = Dot(toPt, edge);
        const float edgeLenSq = Dot(edge, edge);
        float candidate = absMax;
        if (edgeDot <= 0.0f) {
          candidate = std::sqrt(Dot(point - e0, point - e0));
        } else if (edgeDot >= edgeLenSq) {
          candidate = std::sqrt(Dot(point - e1, point - e1));
        } else if (edgeLenSq > 0.0f) {
          candidate = std::sqrt(dist * dist + (side * side) / edgeLenSq);
        }
        if (candidate < absMax) {
          maxDist = dist < 0.0f ? -candidate : candidate;
          absMax = candidate;
        }
        break;
      }
    }
    if (outsideEdge < 0) {
      maxDist = dist;
      absMax = std::fabs(maxDist);
    }
  }
  return maxDist;
}

float SignedDistanceNode(const CollisionMesh& mesh, std::size_t index, const Vector& point, float maxDist) {
  const auto& node = mesh.nodes[index];
  const float absMax = std::fabs(maxDist);
  if (node.low[0] - point[0] >= absMax || point[0] - node.high[0] >= absMax ||
      node.low[2] - point[2] >= absMax || point[2] - node.high[2] >= absMax ||
      node.low[1] - point[1] >= absMax || point[1] - node.high[1] >= absMax)
    return maxDist;
  if (!node.children.empty()) {
    for (const std::uint32_t child : node.children)
      maxDist = SignedDistanceNode(mesh, child, point, maxDist);
    return maxDist;
  }
  return SignedDistanceToFaces(mesh, point, node.firstFace, node.faces, maxDist);
}

} // namespace

float SignedDistanceToBoundary(const CollisionMesh& mesh, const Vector& point) {
  constexpr float kFar = 1e30f;
  if (mesh.faces.empty())
    return kFar;
  if (!mesh.nodes.empty() && !mesh.faceLists.empty())
    return SignedDistanceNode(mesh, 0, point, kFar);
  return SignedDistanceToFaces(mesh, point, 0, static_cast<std::uint32_t>(mesh.faces.size()), kFar);
}

float SolidWorld::SignedDistanceToBoundary(std::size_t number, const Vector& point) const {
  const Object& object = m_objects[number];
  const CollisionMesh& mesh = m_meshes[object.mesh];
  const Vector local = Transform(object.inverse, point);
  float best = 1e30f;
  for (std::size_t i = 0; i < mesh.shapes.size(); ++i) {
    if (!object.bones.empty() && !object.bones[i].second)
      continue;
    const Vector p = object.bones.empty() ? local : Transform(*object.bones[i].second, local);
    const float d = DistanceTo(mesh.shapes[i], p);
    if (std::fabs(d) < std::fabs(best))
      best = d;
  }
  if (!mesh.faces.empty()) {
    const float d = vexxed::SignedDistanceToBoundary(mesh, local);
    if (std::fabs(d) < std::fabs(best))
      best = d;
  }
  return best >= 1e29f ? best : best * object.scale;
}

Vector SolidWorld::Slide(Vector start, Vector movement, float radius, bool climbs) const {
  constexpr int kMostHits = 5; // in a corner, a ball could go from wall to wall for ever
  constexpr float kGap = 0.002f;
  constexpr float kSteep = 0.70710678f; // height of the normal of a slope of 45 degrees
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
    const Vector& surface = hit->normal;
    const Vector normal = !climbs && surface[1] > 0 && surface[1] < kSteep ? Direction({surface[0], 0, surface[2]}, surface) : surface;
    movement = movement - normal * Dot(movement, normal);
    // Between two walls there is only one way: along both.
    if (i > 0 && Dot(movement, lastNormal) < 0) {
      const Vector along = Direction(Cross(normal, lastNormal), {});
      movement = along * Dot(movement, along);
    }
    lastNormal = normal;
  }
  return start;
}

} // namespace vexxed
