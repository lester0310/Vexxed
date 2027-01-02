// The small game with tiles that fall when somebody leaves them (w2_minigame_tdropeas, w5_minigame_tdrophar). Without graphics.
//
// Vexx plays against up to three shadows of himself. Each tile that a player leaves gives him a point, and is away for some
// seconds: the links of the tile do that. The rules follow FallAwayGameReferee.cpp and FallAwayGameAI.cpp of Vexx Decompiled.
#pragma once

#include "game/mini_game.hpp"

#include <functional>
#include <utility>
#include <vector>

namespace vexxed {

class TileGame : public MiniGame {
public:
  // What the game needs to know of the level, and changes in it. `tile`: the number of the object
  struct Level {
    const SolidWorld& solids;
    std::function<bool(std::size_t tile)> isThere;
    std::function<void(std::size_t tile)> leave; // a shadow leaves it, or somebody touches its side
    // The tiles that rot and fall, and what to do when somebody touches the side of one: then all go through it
    std::function<std::vector<std::pair<std::size_t, Vector>>()> rottenTiles = {};
    std::function<void(std::size_t rotten)> letThrough = {};
    std::function<std::size_t()> groundOfVexx = {}; // the object on which he stands. Without it, his place tells
  };
  struct Footing {
    std::size_t tile = kNone;   // the number of the one below him, in `Tiles`
    std::size_t ground = kNone; // the one on which he stands
    std::size_t beside = kNone; // the one whose side he touches
  };
  struct Shadow : MiniGame::Shadow, Footing {
    std::size_t goal = kNone, before = kNone; // tiles
    float waiting = -1;                       // seconds, before a sharp turn; below 0: he does not wait
    float jumping = 0;                        // seconds that he still holds the button
    bool jumps = false;                       // he presses it just now
  };

  // Nothing if the level is no such game. `rounds`: that he has played before
  static std::optional<TileGame> Find(const LinkedLevel& level, int rounds);

  // `vexx`: the player
  void Update(const VexxSettings& settings, const Level& level, const Vexx& vexx, float seconds);

  // All tiles, once, when the round is over: they are there again.
  std::vector<std::size_t> TakeReturningTiles();

  std::size_t CountShadows() const override { return m_shadows.size(); }
  const Shadow& GetShadow(std::size_t number) const override { return m_shadows[number]; }
  const std::vector<Shadow>& Shadows() const { return m_shadows; }

private:
  struct Tile {
    std::size_t object;
    Vector position;
    std::vector<std::size_t> neighbors;
    int users = 0;                            // players above it
    std::optional<std::size_t> reservedFor{}; // m_guest: 0 for Vexx, 1..N for shadows; cleared when that player lands on it
  };

  bool IsOut(const Vector& position) const { return position[1] < m_height - 2; }
  std::size_t FindBelow(const Vector& position) const;
  std::size_t FindNearest(const Vector& position, const Level& level) const;
  std::size_t FindNext(const Shadow& shadow, const Level& level, bool& jumps) const;
  std::size_t FindGround(const Level& level, const Footing& footing, const Vexx& body, bool isVexx) const;
  bool Follow(const Level& level, std::size_t playerIndex, Player& player, Footing& footing, const Vexx& body);
  void TouchSides(const Level& level, Footing& footing, const Vexx& body) const;
  std::optional<Vector> Return(const Level& level, std::size_t playerIndex);
  void Think(Shadow& shadow, const Level& level);
  void JumpTo(Shadow& shadow, std::size_t tile);
  void Step(const VexxSettings& settings, const Level& level, const Vexx& vexx);

  std::vector<Tile> m_tiles;
  bool m_haveReturned = false;
  float m_height = 0; // of the tiles
  Footing m_footing;  // of Vexx
  std::vector<Shadow> m_shadows;
};

} // namespace vexxed
