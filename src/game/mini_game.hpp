// What the small games against shadows of Vexx have in common: the rounds, the points, and who comes back after a fall. Without graphics.
//
// A round takes 30 seconds. After three rounds, with one shadow less each time, the heart appears. The rules follow Referee.cpp of
// Vexx Decompiled. See docs/notes/minigames.md.
#pragma once

#include "creatures/creature.hpp"
#include "game/level_links.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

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
  // What a player does with his claws and feet
  struct Fighter {
    Vexx::Action action = Vexx::Action::Idle;
    float time = 0;      // since it began
    int attack = 0;      // its number
    int struckBy = 0;    // the number of the last blow that he has felt
  };
  struct Shadow : Player, Fighter {
    Vexx body;
    float speed = 0;           // how far he pushes the stick
    std::size_t point = kNone; // the object where he begins: the "fingered" actor of the shadow in CMiniGameReferee::Setup
  };
  struct Knock { // Vexx is struck
    Vector source{};
    std::optional<Vector> thrown{};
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

  void Strike(const Blow& blow) { m_blows.push_back(blow); } // of Vexx, for the next Update

  // Each of them once
  std::optional<Result> TakeResult() { return std::exchange(m_result, std::nullopt); }
  Next TakeNext() { return std::exchange(m_next, Next::Nothing); }
  std::optional<Knock> TakeKnock() { return std::exchange(m_knock, std::nullopt); }
  std::optional<Vector> TakePush() { return std::exchange(m_push, std::nullopt); }     // player-to-player collision push for Vexx
  std::optional<Vector> TakeReturn() { return std::exchange(m_return, std::nullopt); } // Vexx comes back here
  bool TakeDeathOfVexx() { return std::exchange(m_killsVexx, false); }                 // he had the fewest points, and dies now
  // The point of the shadow that has lost: it ends with him.
  std::optional<std::size_t> TakeEndedPoint() { return std::exchange(m_endedPoint, std::nullopt); }

  std::size_t Referee() const { return m_referee; }
  bool HoldsVexx() const { return !m_isPlaying || (IsOver() && !m_isFree) || m_vexx.outFor >= 0; }
  // After a round CWaitForRespawnAI holds him: he does not move sideways, and only falls while he is in the air.
  bool StopsVexx() const { return m_hasEnded && !m_isFree; }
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

  enum class Outcome { Both, Defended, Works }; // of a blow: both are struck, or only the one who strikes, or the other one
  static bool IsSlash(Vexx::Action action);
  static bool IsKnocked(Vexx::Action action);
  static AttackKind KindOf(Vexx::Action action);
  static bool TouchesBody(const Vector& body, const Vector& point, float radius);
  static bool Moves(Vexx::Action attack, bool& flies); // whether the one who is struck flinches, or `flies` away. False: nothing happens to him
  static void Follow(Fighter& fighter, const Vexx& body, int& attacks);
  static Outcome Compare(const Fighter& struck, const Fighter& attacker);
  static Vector Throw(const Vexx& attacker, Vexx::Action attack); // the speed that it gives
  static bool Feels(Shadow& shadow, const Blow& blow);            // it touches him, and it is a new one
  bool Answer(const VexxSettings& settings, Shadow& shadow, const Vexx& vexx); // to a blow of Vexx. True: the shadow is thrown or flinches

  int StartingShadows(int rounds) { return 3 - (m_rounds = std::clamp(rounds, 0, 2)); }
  static constexpr float kRoundTime = 30;
  bool IsOver() const { return m_time > kRoundTime; }
  void AdvanceRound();                         // for one step
  bool ComesBack(Player& player, bool isOut);  // the same; true if he has waited long enough
  // CMiniGameReferee::NoCollisionWith: living players collide and separate; fallen/dead players do not collide.
  void SeparatePlayers(const SolidWorld& solids, const Vector& vexxPosition, const std::vector<Shadow*>& shadows);
  // CTakeAwayUserControlAI<WaitForRespawnBehavior>::CStateHold::Update, when the round is over: nobody moves sideways, who is in the air
  // only falls, and the player with the fewest points dies as soon as he stands on the ground. After the last round Vexx is free again
  // once he stands. Call it in each step, with all shadows, after they have moved.
  void HoldPlayers(const Vexx& vexx, const std::vector<Shadow*>& shadows);
  // Calls `step` for each step in this time
  template <typename Step> void Repeat(float seconds, const Step& step) {
    constexpr float kMost = 0.1f; // after a pause
    for (m_rest += std::min(seconds, kMost); m_rest >= Vexx::kStep; m_rest -= Vexx::kStep)
      step();
  }

  std::size_t m_referee = kNone;
  Player m_vexx;
  std::optional<Vector> m_return;
  Fighter m_fighter; // Vexx
  std::vector<Blow> m_blows;
  std::optional<Knock> m_knock;
  std::optional<Vector> m_push;

private:
  void EndRound();

  static constexpr std::size_t kVexxIsWorst = 0; // in m_worst; a shadow is its number + 1

  int m_rounds = 0;
  bool m_isPlaying = false, m_hasEnded = false, m_isFinished = false;
  bool m_isFree = false; // after the last round: the hold of Vexx is over
  std::optional<std::size_t> m_endedPoint;
  std::optional<std::size_t> m_worst; // CMiniGameReferee::AssignRanks: who still has to die after this round
  bool m_killsVexx = false;
  float m_time = 0, m_rest = 0; // of the round; less than a step
  Result m_last;
  std::optional<Result> m_result;
  Next m_next = Next::Nothing;
};

} // namespace vexxed
