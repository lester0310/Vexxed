// The paths of a level: curves through some points, that lifts, platforms, boulders and other objects follow.
//
// They stand beside the objects in the .ati files:
//   PATH + name  ID the number that objects use in their setting PATHID; TYPE Open: once, Closed: round and round,
//                PingPong: there and back; STARTATCLOSESTNODE: the points are places in the level, or else only the way
//                from one point to the next counts; USEROTATION: objects turn as the points do
//   NODES, NODE  POS, QROT the turn as a quaternion, TIME the seconds to get here, STOPTIME how long to wait here,
//                TENSION, BIAS and CONTINUITY the shape of the curve
// The rules follow path.cpp and path_node.cpp of Vexx Decompiled. USESCALE and NORMALIZE are not used on the GameCube.
#pragma once

#include "compiled_text.hpp"
#include "matrix.hpp"
#include "vector.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class LevelPath {
public:
  enum class Type : std::uint8_t { Once, Loop, ThereAndBack };

  struct Point {
    Vector position{};
    std::array<float, 4> turn{0, 0, 0, 1}; // x, y, z, w
    float duration = 0; // seconds to get here
    float pause = 0;    // seconds
    float tension = 0, bias = 0, continuity = 0;
  };

  // The way is divided into parts: waiting at a point (`from` and `to` are the same) and going to the next one, in turn.
  struct Part {
    float begin = 0, end = 0; // seconds from the start of the path
    std::size_t from = 0, to = 0;
    bool IsWaiting() const { return from == to; }
  };

  // `points` must not be empty.
  LevelPath(std::string name, std::uint32_t id, Type type, bool isAbsolute, bool turns, std::vector<Point> points);
  // Nothing for a path without points
  static std::optional<LevelPath> Read(const TextPart& part);

  const std::string& Name() const { return m_name; }
  std::uint32_t Id() const { return m_id; }
  Type Kind() const { return m_type; }
  bool IsAbsolute() const { return m_isAbsolute; }
  bool Turns() const { return m_turns; }
  float Length() const { return m_length; } // seconds, there and back if it is such a path
  const std::vector<Point>& Points() const { return m_points; }
  const std::vector<Part>& Parts() const { return m_parts; }

  float Wrap(float time) const; // into the length of the path, by the rule of its type
  // The number of the part at this time. Waiting goes first, also where it takes no time.
  std::size_t FindPart(float time) const;
  Vector Position(float time) const;
  LevelPath WithLengthOne() const; // the same way, but it takes 1 in all, and each part of it as much as it is long
  LevelPath ByDistance() const; // the same way, but its times are lengths of the way (for paths without pauses): NormalizeByDistance
  Matrix Turn(float time) const; // only the turn
  std::size_t ClosestPoint(const Vector& position) const;
  float ArriveTime(std::size_t point) const { return m_parts[2 * point].begin; } // the first time

private:
  using Curve = std::array<Vector, 4>; // the factors of 1, t, t * t and t * t * t

  void MakeParts();
  void MakeCurves();
  // Between which points it is, in the order of the points, and how far
  struct Spot {
    std::size_t point, next;
    float part;
  };
  Spot Find(float time) const;

  std::string m_name;
  std::uint32_t m_id;
  Type m_type;
  bool m_isAbsolute, m_turns;
  float m_length = 0;
  std::vector<Point> m_points;
  std::vector<Part> m_parts;
  std::vector<Curve> m_curves; // from each point to the next
};

} // namespace vexxed
