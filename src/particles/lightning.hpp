// Lightning between two places: a line of short pieces, each of which slowly changes its direction. Without graphics.
//
//   Each frame: Update(from, to, seconds), and draw a trail along Points() and along each of Branches().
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
  int lifetime = -1;  // steps; below 0: no end
  bool hasBranches = false;
  int leastBranchLifetime = 20, mostBranchLifetime = 120, leastBranchPieces = 20, mostBranchPieces = 80;
};

class Lightning {
  struct Piece {
    Vector offset{}, change{}; // added to the direction to the target
    float length = 0, lengthChange = 0;
    int steps = 0;
  };
  struct Branch {
    std::size_t start; // at this one of Points()
    std::size_t pieces; // at most
    int left; // steps
    std::vector<Piece> line{};
    std::vector<Vector> points{};
  };

public:
  explicit Lightning(const LightningSettings& settings, std::uint32_t seed = 1) : m_settings(settings), m_chance(seed), m_left(settings.lifetime) {}

  void Update(const Vector& from, const Vector& to, float seconds);
  bool IsOver() const { return m_left == 0; }
  const std::vector<Vector>& Points() const { return m_points; } // the first is `from`, the last `to`
  const std::vector<Branch>& Branches() const { return m_branches; }

private:
  void Step(const Vector& from, const Vector& to);
  // Fills `points` after the first one, until the line is as far as the target
  void Follow(std::vector<Piece>& line, std::vector<Vector>& points, std::size_t most, const Vector& direction, const Vector& to, bool canBranch);

  LightningSettings m_settings;
  Chance m_chance;
  int m_left;
  std::vector<Piece> m_pieces;
  std::vector<Vector> m_points;
  std::vector<Branch> m_branches;
  float m_waiting = 1; // seconds that are less than a step
};

} // namespace vexxed
