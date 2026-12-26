// The small game in which the players collect rings in an arena (w1_minigame_tosseasy, w4_minigame_tosshard). Without graphics.
//
// Vexx plays against up to three shadows of himself. Rings fall from the sky, twenty at once when only a few are left. Whoever is struck
// loses some of his, and they fly around. The rules follow RingsGameReferee.cpp, RingsGameAI.cpp and, for the blows, Referee.cpp of
// Vexx Decompiled.
#pragma once

#include "creatures/creature.hpp"
#include "game/mini_game.hpp"

#include <functional>
#include <random>
#include <vector>

namespace vexxed {

class RingGame : public MiniGame {
public:
  enum class RingEnd { TakenByVexx, TakenByShadow, Lost };
  // What the game needs to know of the level, and changes in it. `ring`: the number of the object
  struct Level {
    const SolidWorld& solids;
    std::function<std::size_t(const Vector& position)> appear; // the new ring, or kNone. It can be one that was there before
    std::function<void(std::size_t ring, const Vector& position)> move;
    std::function<void(std::size_t ring, RingEnd end)> remove;
  };
  struct Ring {
    std::size_t object;
    Vector position{}, speed{};
    bool isThrown = false; // out of a player: nobody can take it before it has touched the ground
    bool rests = false;
  };
  // What a player does with his claws and feet
  struct Fighter {
    Vexx::Action action = Vexx::Action::Idle;
    float time = 0;      // since it began
    int attack = 0;      // its number
    int struckBy = 0;    // the number of the last blow that he has felt
  };
  enum class Button { Jump, LongJump, Crouch, Attack, Kick };
  struct Press { // of a button; the next one waits until this time is over
    Button button;
    float seconds;
    float time = 0;
    bool isDone = false;
  };
  struct Shadow : MiniGame::Shadow, Fighter {
    Vector home{};                         // above it he comes back
    std::size_t ring = kNone;              // the object of the nearest one that no other shadow wants
    Vector goal{};
    std::vector<std::size_t> way{};        // way points, if something is between him and the goal
    std::size_t wayEnd = WayPoints::kNone;
    std::vector<Press> presses{};
    bool fightsVexx = false;
  };
  struct Knock { // Vexx is struck
    Vector source{};
    std::optional<Vector> thrown{};
  };

  // Nothing if the level is no such game. `rounds`: that he has played before. `level` must stay as it is.
  static std::optional<RingGame> Find(const LinkedLevel& level, int rounds, std::uint32_t seed = 1);

  // `vexx`: the player
  void Update(const VexxSettings& settings, const Level& level, const Vexx& vexx, float seconds);
  void Strike(const Blow& blow) { m_blows.push_back(blow); } // of Vexx, for the next Update

  std::optional<Knock> TakeKnock() { return std::exchange(m_knock, std::nullopt); } // once each
  std::size_t CountShadows() const override { return m_shadows.size(); }
  const Shadow& GetShadow(std::size_t number) const override { return m_shadows[number]; }
  const std::vector<Shadow>& Shadows() const { return m_shadows; }
  const std::vector<Ring>& Rings() const { return m_rings; }

private:
  struct Round { // an upright cylinder
    Vector middle{};
    float radius = 0, half = 0;
    bool Contains(const Vector& point) const;
  };
  enum class Outcome { Both, Defended, Works }; // of a blow: both are struck, or only the one who strikes, or the other one

  float Random(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_random); }
  bool HappensWith(int percent) { return std::uniform_int_distribution<int>(0, 99)(m_random) < percent; }
  static bool IsOut(const Vector& position) { return position[1] <= -1; }
  bool IsRingOut(const Vector& position) const;
  static void Follow(Fighter& fighter, const Vexx& body, int& attacks);
  void AddRing(const Level& level, const Ring& ring);
  void DropRing(const Level& level);
  void MoveRing(const Level& level, Ring& ring) const;
  void UpdateRings(const Level& level, const Vexx& vexx);
  void FindRings();
  void Scatter(const Level& level, Player& player, const Vector& position, AttackKind kind);
  static Outcome Compare(const Fighter& struck, const Fighter& attacker);
  Vector Throw(const Vexx& attacker, Vexx::Action attack) const; // the speed that it gives
  void StrikeShadow(const VexxSettings& settings, const Level& level, Shadow& shadow, const Vexx& vexx, const Blow& blow);
  void StrikeVexx(const VexxSettings& settings, const Level& level, Shadow& shadow, const Vexx& vexx);
  void Think(Shadow& shadow, const Vexx& vexx);
  Vector FindPoint(const Vexx& body) const;
  void ChooseWay(Shadow& shadow);
  bool StartFight(Shadow& shadow, const Vexx& vexx);
  static VexxControls PressButtons(Shadow& shadow);
  void Step(const VexxSettings& settings, const Level& level, const Vexx& vexx);

  // Of the referee's type
  float m_lostBySmash = 50, m_lostByOthers = 20; // percent
  float m_nearest = 1, m_farthest = 7;           // from the middle, where rings fall
  int m_fewest = 5, m_wave = 20;
  float m_ringSpeed = 2.5f, m_ringSpeedRange = 3;
  float m_knockUp = 40, m_uppercutKnock = 0.5f, m_slashKnock = 5;

  const WayPoints* m_ways = nullptr;
  Vector m_middle{}; // rings come from here
  Round m_arena;
  std::optional<Round> m_hole;
  std::vector<Vector> m_points; // where shadows go without a ring
  std::optional<Vector> m_start; // of Vexx; he comes back above it
  std::vector<Ring> m_rings;
  std::vector<Shadow> m_shadows;
  Fighter m_fighter; // Vexx
  std::vector<Blow> m_blows;
  int m_attacks = 0; // of the shadows
  std::optional<Knock> m_knock;
  std::minstd_rand m_random;
};

} // namespace vexxed
