#include "mini_game.hpp"

#include <cmath>

namespace vexxed {

float MiniGame::FlatSquare(const Vector& a, const Vector& b) {
  const float x = a[0] - b[0], z = a[2] - b[2];
  return x * x + z * z;
}

float MiniGame::YawTo(const Vector& from, const Vector& to) { return std::atan2(from[0] - to[0], from[2] - to[2]); }

float MiniGame::Turn(float from, float to) { return std::fabs(std::remainder(to - from, 2 * 3.14159265f)); }

void MiniGame::Hear(std::string_view message) {
  if (SameName(message, "RoundStart")) {
    m_isPlaying = true;
    m_time = 0;
  } else if (SameName(message, "nextround") && m_hasEnded && !m_isFinished) {
    m_isFinished = m_last.isBest && m_last.rounds == 3;
    if (m_isFinished)
      m_next = Next::Heart;
    else if (!m_last.isLast) // otherwise Vexx leaves the level
      m_next = Next::Round;
  }
}

void MiniGame::EndRound() {
  m_hasEnded = true;
  const std::size_t count = CountShadows();
  int most = 0, least = count == 0 ? 0 : GetShadow(0).points;
  for (std::size_t i = 0; i < count; ++i) {
    most = std::max(most, GetShadow(i).points);
    least = std::min(least, GetShadow(i).points);
  }
  m_last.isBest = m_vexx.points >= most;
  m_last.isLast = !m_last.isBest && m_vexx.points < least;
  m_last.isLastRound = count <= 1;
  m_last.rounds = m_last.isLast ? 0 : m_rounds + 1;
  m_result = m_last;
}

void MiniGame::AdvanceRound() {
  if (!m_isPlaying)
    return;
  m_time += Vexx::kStep;
  if (IsOver() && !m_hasEnded)
    EndRound();
}

bool MiniGame::ComesBack(Player& player, bool isOut) {
  constexpr float kReturnsAfter = 3;
  if (!ShowsPoints() || (player.outFor < 0 && !isOut))
    return false;
  player.outFor = std::max(player.outFor, 0.0f) + Vexx::kStep;
  return player.outFor >= kReturnsAfter;
}

} // namespace vexxed
