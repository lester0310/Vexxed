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
  for (; m_waiting >= kStep; m_waiting -= kStep)
    Step(from, to);
}

// UpdateBranch and SwooshifyBranch of LightningBolt.cpp. The side branches are missing.
void Lightning::Step(const Vector& from, const Vector& to) {
  const float most = std::sin(m_settings.spread * kPi / 180), turn = std::sin(10 * kPi / 180);
  const Vector way = to - from;
  const float distance = Length(way);
  const Vector direction = Direction(way, {1, 0, 0});
  m_points.assign(1, from);
  for (std::size_t i = 0; i < kMostPieces; ++i) {
    if (i == m_pieces.size())
      m_pieces.emplace_back();
    Piece& piece = m_pieces[i];
    if (piece.steps == 0) {
      const Vector next = {m_chance.Around(most), m_chance.Around(most), m_chance.Around(most)}, change = next - piece.offset;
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
    const Vector place = m_points.back() + Direction(direction + piece.offset, direction) * piece.length;
    if (Dot(place - from, direction) >= distance)
      break;
    m_points.push_back(place);
  }
  m_points.push_back(to);
  for (std::size_t i = 0; i < m_points.size(); ++i)
    m_points[i][1] += std::sin(kPi * static_cast<float>(i) / static_cast<float>(m_points.size() - 1)) * m_settings.wave;
}

} // namespace vexxed
