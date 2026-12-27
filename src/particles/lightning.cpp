#include "lightning.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kPi = 3.14159265f, kStep = 1.0f / 60;
constexpr std::size_t kMostPieces = 198;

} // namespace

void Lightning::Update(const Vector& from, const Vector& to, float seconds) {
  m_waiting = std::min(m_waiting + seconds, 4 * kStep);
  for (; m_waiting >= kStep && !IsOver(); m_waiting -= kStep) {
    Step(from, to);
    if (m_left > 0)
      --m_left;
  }
}

// UpdateBranch of LightningBolt.cpp
void Lightning::Follow(std::vector<Piece>& line, std::vector<Vector>& points, std::size_t most, const Vector& direction, const Vector& to, bool canBranch) {
  constexpr std::size_t kMostBranches = 3;
  constexpr float kBranches = 0.05f;
  const float spread = std::sin(m_settings.spread * kPi / 180), turn = std::sin(10 * kPi / 180);
  for (std::size_t i = 0; i < most; ++i) {
    if (canBranch && m_branches.size() < kMostBranches && m_chance.Between(0, 1) < kBranches) {
      const auto pieces = static_cast<std::size_t>(std::lround(m_chance.Between(static_cast<float>(m_settings.leastBranchPieces), static_cast<float>(m_settings.mostBranchPieces))));
      const auto left = static_cast<int>(std::lround(m_chance.Between(static_cast<float>(m_settings.leastBranchLifetime), static_cast<float>(m_settings.mostBranchLifetime))));
      m_branches.push_back({i + 1, pieces, left});
    }
    if (i == line.size())
      line.emplace_back();
    Piece& piece = line[i];
    if (piece.steps == 0) {
      const Vector next = {m_chance.Around(spread), m_chance.Around(spread), m_chance.Around(spread)}, change = next - piece.offset;
      const float largest = std::max({std::fabs(change[0]), std::fabs(change[1]), std::fabs(change[2])});
      piece.steps = std::max({static_cast<int>(std::lround(largest / turn)), m_settings.leastSteps, 1});
      const float part = 1 / static_cast<float>(piece.steps);
      piece.change = change * part;
      const float length = std::max(m_settings.length + m_chance.Around(m_settings.lengthSpread), 0.02f);
      piece.lengthChange = piece.length > 0 ? (length - piece.length) * part : 0;
      if (piece.length <= 0)
        piece.length = length;
    }
    --piece.steps;
    piece.offset = piece.offset + piece.change;
    piece.length += piece.lengthChange;
    const Vector place = points.back() + Direction(direction + piece.offset, direction) * piece.length;
    if (Dot(to - place, direction) <= 0)
      break;
    points.push_back(place);
  }
}

// CLightning::Update and SwooshifyBranch
void Lightning::Step(const Vector& from, const Vector& to) {
  const Vector direction = Direction(to - from, {1, 0, 0});
  m_points.assign(1, from);
  Follow(m_pieces, m_points, kMostPieces, direction, to, m_settings.hasBranches);
  m_points.push_back(to);
  for (std::size_t i = 0; i < m_points.size(); ++i)
    m_points[i][1] += std::sin(kPi * static_cast<float>(i) / static_cast<float>(m_points.size() - 1)) * m_settings.wave;
  std::erase_if(m_branches, [&](const Branch& branch) { return branch.left <= 0 || branch.start >= m_points.size(); });
  for (Branch& branch : m_branches) {
    --branch.left;
    branch.points.assign(1, m_points[branch.start]);
    Follow(branch.line, branch.points, branch.pieces, direction, to, false);
  }
}

} // namespace vexxed
