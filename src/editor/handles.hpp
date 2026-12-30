// What the mouse points at in the picture of a level, and how far it has pulled a handle. Only the calculation, so that it can be tested.
#pragma once

#include "files/matrix.hpp"
#include "files/vector.hpp"

#include <array>
#include <optional>
#include <vector>

namespace vexxed::editor {

using Spot = std::array<float, 2>; // on the screen, y down

struct Ray {
  Vector from{}, along{}; // length 1
  Vector At(float distance) const { return {from[0] + along[0] * distance, from[1] + along[1] * distance, from[2] + along[2] * distance}; }
};

// A camera and the part of the window that shows its picture. It looks towards smaller z, as those of the game do.
struct Lens {
  Matrix view = kNoChange; // from the level to the camera
  float fieldOfView = 60;  // degrees, up and down
  Spot corner{}, size{1, 1};

  std::optional<Spot> Project(const Vector& point) const; // nothing if it is behind the camera
  Ray Through(const Spot& spot) const;
  float DepthOf(const Vector& point) const;
  // So long is one point of the screen at the distance of this place
  float SizeOfPoint(const Vector& place) const;
};

// How far along the ray it meets the triangle, from either side
std::optional<float> HitTriangle(const Ray& ray, const Vector& a, const Vector& b, const Vector& c);
// Whether it meets the box at all before `farthest`
bool HitsBox(const Ray& ray, const Vector& low, const Vector& high, float farthest);
std::optional<float> HitPlane(const Ray& ray, const Vector& point, const Vector& normal);

enum class Tool { Move, Turn, Scale };

using Axes = std::array<Vector, 3>;
inline constexpr Axes kLevelAxes = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
Axes AxesOf(const Vector& degrees); // those of an object that stands like this

// Three handles at the place of an object, along the axes of the level, or for Scale those of the object. All: the middle
struct Handles {
  enum class Part { None, X, Y, Z, All };
  static constexpr float kLength = 90; // points of the screen

  static Part Find(const Lens& lens, Tool tool, const Vector& place, const Spot& mouse, const Axes& axes = kLevelAxes);
  // The points of the circle that turns around this axis
  static std::vector<Vector> Circle(const Vector& place, std::size_t axis, float radius);

  // How far the mouse has pulled a handle since it took it. For Move: the way. For Turn: degrees around the axis. For Scale: the factors
  static Vector Pull(const Lens& lens, Tool tool, Part part, const Vector& place, const Spot& from, const Spot& to,
                     const Axes& axes = kLevelAxes);
};

float Snap(float value, float step); // to a multiple of it. 0: not at all

// Turned by this many degrees around an axis of the level
Vector TurnDegrees(const Vector& degrees, std::size_t axis, float by);

} // namespace vexxed::editor
