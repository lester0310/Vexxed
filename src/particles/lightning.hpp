// Lightning between two places: a line of short pieces, each of which slowly changes its direction. Without graphics.
//
//   Each frame: Update(from, to, seconds), and draw a trail along Points().
#pragma once

#include "files/vector.hpp"
#include "particles/emitter_shape.hpp"

#include <vector>

namespace vexxed {

struct LightningSettings {
  float wave = 1;    // meters that its middle is higher
  float spread = 60; // degrees: how far a piece can point away from the target
  float length = 0.35f, lengthSpread = 0.15f; // of a piece
  int leastSteps = 5; // so many steps until a piece has its next direction
};

class Lightning {
public:
  explicit Lightning(const LightningSettings& settings, std::uint32_t seed = 1) : m_settings(settings), m_chance(seed) {}

  void Update(const Vector& from, const Vector& to, float seconds);
  const std::vector<Vector>& Points() const { return m_points; } // the first is `from`, the last `to`

private:
  struct Piece {
    Vector offset{}, change{}; // added to the direction to the target
    float length = 0, lengthChange = 0;
    int steps = 0;
  };
  void Step(const Vector& from, const Vector& to);

  LightningSettings m_settings;
  Chance m_chance;
  std::vector<Piece> m_pieces;
  std::vector<Vector> m_points;
  float m_waiting = 1; // seconds that are less than a step
};

} // namespace vexxed
