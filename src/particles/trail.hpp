// A trail behind something that moves: points where it was, joined to a ribbon or a tube. Without graphics.
// The rules follow swoosh.cpp of Vexx Decompiled.
#pragma once

#include "files/trails.hpp"
#include "files/vector.hpp"
#include "particles/emitter_shape.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace vexxed {

class Trail {
public:
  struct Source {
    Vector place{};
    float roll = 0;                // radians, for TrailSettings::turns
    Vector scale{1, 1, 1};         // for TrailSettings::scales
    std::optional<Vector> other{}; // the other side of the ribbon, for TrailSettings::hotPoint
  };
  // A piece of the surface. The corners go around it.
  struct Quad {
    struct Corner {
      Vector place;
      std::array<std::uint8_t, 4> color;
      float x, y; // in the picture, which continues outside of 0 to 1
    };
    std::array<Corner, 4> corners;
  };

  // The settings must stay.
  Trail(const TrailSettings& settings, Chance& chance);

  // All of it at once, for a line that is there only for one frame
  static Trail Along(const TrailSettings& settings, Chance& chance, std::span<const Vector> points);
  // `source`: null when it is gone; the trail then ends by itself. `passed`: seconds
  void Update(float passed, const Source* source);
  bool IsOver() const { return m_isOver; }

  int Picture() const { return m_picture; }
  void AddQuads(const Vector& camera, std::vector<Quad>& out) const;

private:
  static constexpr std::size_t kMostPoints = 400;

  struct Point {
    Source source;
    std::array<Vector, 8> corners{}; // of the cross section, seen from the place
    Vector side{}, direction{};
    float length = 0; // to the next point
    double born = 0;
    float opacity = 1, size = 1;
  };
  struct Axes {
    Vector normal, side, direction;
  };

  void AddPoints(const Source& source);
  void AddPoint(double time, const Source& source);
  void ShapePoint(Point& point, const Axes& axes) const;
  bool AgePoints(); // false: nothing is left

  const TrailSettings* m_settings;
  std::deque<Point> m_points; // the oldest first; the newest has no shape yet
  double m_time = 0, m_lastSample = 0;
  float m_length = 0;     // of all pieces
  float m_lostLength = 1; // of those that are gone
  float m_opacity;
  Vector m_side{};
  // For TrailSettings::isSmooth, which draws the way to the place before the last one
  std::optional<Source> m_waiting;
  Vector m_before{}, m_otherBefore{};
  int m_firstPicture, m_picture;
  bool m_isOver = false;
};

} // namespace vexxed
