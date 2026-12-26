// The small game with tiles that fall when somebody leaves them (w2_minigame_tdropeas, w5_minigame_tdrophar). Without graphics.
//
// Vexx plays against up to three shadows of himself. Each tile that a player leaves gives him a point, and is away for some
// seconds: the links of the tile do that. A round takes 30 seconds. After three rounds, with one shadow less each time, the
// heart appears. The rules follow Referee.cpp, FallAwayGameReferee.cpp and FallAwayGameAI.cpp of Vexx Decompiled.
#pragma once

#include "game/level_links.hpp"
#include "player/vexx.hpp"

#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace vexxed {

class TileGame {
public:
  static constexpr std::size_t kNone = LinkedLevel::kNone;
  static constexpr char kValues[] = "data\\history\\multiplayer.hst"; // the file of the values below
  static constexpr int kRounds = 21, kHasWon = 28, kRoundIsOver = 29;

  // What the game needs to know of the level, and changes in it. `tile`: the number of the object
  struct Level {
    const SolidWorld& solids;
    std::function<bool(std::size_t tile)> isThere;
    std::function<void(std::size_t tile)> leave; // a shadow leaves it
  };
  struct Player {
    std::size_t tile = kNone;   // the number of the one below him, in `Tiles`
    std::size_t ground = kNone; // the one on which he stands
    int points = 0;
    float outFor = -1; // seconds since he fell; below 0: he plays
  };
  struct Shadow : Player {
    Vexx body;
    std::size_t goal = kNone, before = kNone; // tiles
    float speed = 0;                          // how far he pushes the stick
    float waiting = -1;                       // seconds, before a sharp turn; below 0: he does not wait
    float jumping = 0;                        // seconds that he still holds the button
    bool jumps = false;                       // he presses it just now
  };
  struct Result {
    bool isBest = false, isLast = false; // the most points, also with others; nobody may have less
    bool isLastRound = false;
    int rounds = 0; // that are over now; 0: he begins again
  };
  enum class Next { Nothing, Round, Heart };

  // Nothing if the level is no such game. `rounds`: that he has played before
  static std::optional<TileGame> Find(const LinkedLevel& level, int rounds);

  void Hear(std::string_view message); // the event "Hey" to the referee
  // `vexx`: the player
  void Update(const VexxSettings& settings, const Level& level, const Vexx& vexx, float seconds);

  // Each of them once
  std::optional<Result> TakeResult() { return std::exchange(m_result, std::nullopt); }
  Next TakeNext() { return std::exchange(m_next, Next::Nothing); }
  std::optional<Vector> TakeReturn() { return std::exchange(m_return, std::nullopt); } // Vexx comes back here

  std::size_t Referee() const { return m_referee; }
  bool HoldsVexx() const { return !m_isPlaying || (IsOver() && !m_isFinished) || m_vexx.outFor >= 0; }
  bool ShowsPoints() const { return m_isPlaying && !IsOver(); }
  const Player& Points() const { return m_vexx; }
  const std::vector<Shadow>& Shadows() const { return m_shadows; }

private:
  struct Tile {
    std::size_t object;
    Vector position;
    std::vector<std::size_t> neighbors;
    int users = 0; // players above it
  };

  bool IsOver() const { return m_time > 30; }
  bool IsOut(const Vector& position) const { return position[1] < m_height - 2; }
  std::size_t FindBelow(const Vector& position) const;
  std::size_t FindNearest(const Vector& position, const Level& level) const;
  std::size_t FindNext(const Shadow& shadow, const Level& level, bool& jumps) const;
  void Follow(Player& player, const Vexx& body);
  std::optional<Vector> Return(const Level& level);
  void Think(Shadow& shadow, const Level& level);
  void JumpTo(Shadow& shadow, std::size_t tile);
  void Step(const VexxSettings& settings, const Level& level, const Vexx& vexx);
  void EndRound();

  std::size_t m_referee = kNone;
  std::vector<Tile> m_tiles;
  float m_height = 0; // of the tiles
  Player m_vexx;
  std::vector<Shadow> m_shadows;
  int m_rounds = 0;
  bool m_isPlaying = false, m_hasEnded = false, m_isFinished = false;
  float m_time = 0, m_rest = 0; // of the round; less than a step
  Result m_last;
  std::optional<Result> m_result;
  Next m_next = Next::Nothing;
  std::optional<Vector> m_return;
};

} // namespace vexxed
