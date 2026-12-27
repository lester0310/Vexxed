// What the small games against shadows of Vexx have in common: the rounds, the points, and who comes back after a fall. Without graphics.
//
// A round takes 30 seconds. After three rounds, with one shadow less each time, the heart appears. The rules follow Referee.cpp of
// Vexx Decompiled. See docs/notes/minigames.md.
#pragma once

#include "game/level_links.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

namespace vexxed {

class MiniGame {
public:
  static constexpr std::size_t kNone = LinkedLevel::kNone;
  static constexpr char kValues[] = "data\\history\\multiplayer.hst"; // the file of the values below
  static constexpr int kRounds = 21, kHasWon = 28, kRoundIsOver = 29;

  struct Player {
    int points = 0;
    float outFor = -1; // seconds since he fell; below 0: he plays
  };
  struct Shadow : Player {
    Vexx body;
    float speed = 0; // how far he pushes the stick
  };
  struct Result {
    bool isBest = false, isLast = false; // the most points, also with others; nobody may have less
    bool isLastRound = false;
    int rounds = 0; // that are over now; 0: he begins again
  };
  enum class Next { Nothing, Round, Heart };

  virtual ~MiniGame() = default;
  virtual std::size_t CountShadows() const = 0;
  virtual const Shadow& GetShadow(std::size_t number) const = 0;

  void Hear(std::string_view message); // the event "Hey" to the referee

  // Each of them once
  std::optional<Result> TakeResult() { return std::exchange(m_result, std::nullopt); }
  Next TakeNext() { return std::exchange(m_next, Next::Nothing); }
  std::optional<Vector> TakeReturn() { return std::exchange(m_return, std::nullopt); } // Vexx comes back here

  std::size_t Referee() const { return m_referee; }
  bool HoldsVexx() const { return !m_isPlaying || (IsOver() && !m_isFinished) || m_vexx.outFor >= 0; }
  bool ShowsDisc() const { return !IsOver() && m_vexx.outFor < 0; } // under Vexx
  bool ShowsPoints() const { return m_isPlaying && !IsOver(); }
  const Player& Points() const { return m_vexx; }

protected:
  static constexpr float kFast = 0.95f, kSlow = 0.1f; // the stick
  static constexpr float kReturnsAbove = 5, kAboveGround = 0.6f;

  static float FlatSquare(const Vector& a, const Vector& b); // the distance on the map, squared
  static float YawTo(const Vector& from, const Vector& to);  // as Vexx::yaw: 0 looks towards smaller z
  static float Turn(float from, float to);                   // how far that is, without a sign

  MiniGame() = default;
  MiniGame(const MiniGame&) = default;
  MiniGame(MiniGame&&) = default;
  MiniGame& operator=(const MiniGame&) = default;
  MiniGame& operator=(MiniGame&&) = default;

  int StartingShadows(int rounds) { return 3 - (m_rounds = std::clamp(rounds, 0, 2)); }
  bool IsOver() const { return m_time > 30; }
  void AdvanceRound();                         // for one step
  bool ComesBack(Player& player, bool isOut);  // the same; true if he has waited long enough
  // Calls `step` for each step in this time
  template <typename Step> void Repeat(float seconds, const Step& step) {
    constexpr float kMost = 0.1f; // after a pause
    for (m_rest += std::min(seconds, kMost); m_rest >= Vexx::kStep; m_rest -= Vexx::kStep)
      step();
  }

  std::size_t m_referee = kNone;
  Player m_vexx;
  std::optional<Vector> m_return;

private:
  void EndRound();

  int m_rounds = 0;
  bool m_isPlaying = false, m_hasEnded = false, m_isFinished = false;
  float m_time = 0, m_rest = 0; // of the round; less than a step
  Result m_last;
  std::optional<Result> m_result;
  Next m_next = Next::Nothing;
};

} // namespace vexxed
