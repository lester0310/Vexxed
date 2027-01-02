#include "tile_game.hpp"

#include "files/matrix.hpp"
#include "player/vexx_body.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;

std::optional<TileGame> TileGame::Find(const LinkedLevel& level, int rounds) {
  constexpr float kNeighbor = 4.01f; // squared
  constexpr std::array kPoints{"VexxPoint1", "VexxPoint2", "VexxPoint3"};
  TileGame game;
  std::array<std::optional<Vector>, kPoints.size()> points;
  std::array<std::size_t, kPoints.size()> objects{};
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const auto& object = level.objects[i];
    if (SameName(object.type->code, "MiniGame: FallAwayReferee"))
      game.m_referee = i;
    else if (SameName(object.type->code, "MiniGame: FallAwayPlatform"))
      game.m_tiles.push_back({i, object.position, {}});
    for (std::size_t point = 0; point < kPoints.size(); ++point)
      if (SameName(object.name, kPoints[point])) {
        points[point] = object.position;
        objects[point] = i;
      }
  }
  if (game.m_referee == kNone || game.m_tiles.empty())
    return std::nullopt;
  for (std::size_t i = 0; i < game.m_tiles.size(); ++i)
    for (std::size_t j = 0; j < game.m_tiles.size(); ++j)
      if (i != j && FlatSquare(game.m_tiles[i].position, game.m_tiles[j].position) <= kNeighbor)
        game.m_tiles[i].neighbors.push_back(j);
  game.m_height = game.m_tiles[0].position[1];
  Vector middle{};
  for (const Tile& tile : game.m_tiles)
    middle = middle + tile.position * (1.0f / static_cast<float>(game.m_tiles.size()));
  const int shadows = game.StartingShadows(rounds);
  for (int i = 0; i < shadows; ++i) {
    if (!points[static_cast<std::size_t>(i)])
      continue;
    Shadow shadow;
    shadow.point = objects[static_cast<std::size_t>(i)];
    shadow.body.position = *points[static_cast<std::size_t>(i)] + Vector{0, kAboveGround + 0.05f, 0};
    shadow.body.yaw = YawTo(shadow.body.position, middle);
    game.m_shadows.push_back(shadow);
  }
  return game;
}

// The tile below him, also if it is far below, or away just now
std::size_t TileGame::FindBelow(const Vector& position) const {
  constexpr float kHalf = 1, kRadius = 0.25f;
  if (position[1] < m_height)
    return kNone;
  std::size_t best = kNone;
  float least = (kHalf + kRadius) * (kHalf + kRadius);
  for (std::size_t i = 0; i < m_tiles.size(); ++i) {
    const float x = std::fabs(m_tiles[i].position[0] - position[0]), z = std::fabs(m_tiles[i].position[2] - position[2]);
    const float side = std::max(x, z);
    if (side * side < least) {
      least = side * side;
      best = i;
    }
  }
  return best;
}

std::size_t TileGame::FindNearest(const Vector& position, const Level& level) const {
  std::size_t best = kNone;
  float least = 0;
  for (std::size_t i = 0; i < m_tiles.size(); ++i) {
    const float distance = FlatSquare(position, m_tiles[i].position);
    if ((best == kNone || distance < least) && level.isThere(m_tiles[i].object)) {
      best = i;
      least = distance;
    }
  }
  return best;
}

// CFallAwayGameAI::FindPath: the neighbor for which he turns least; if there is none, one behind a gap
std::size_t TileGame::FindNext(const Shadow& shadow, const Level& level, bool& jumps) const {
  constexpr float kFar = 9.1f; // squared
  if (shadow.tile == kNone)
    return kNone;
  if (shadow.goal != kNone && shadow.goal != shadow.tile && level.isThere(m_tiles[shadow.goal].object))
    return shadow.goal;
  const auto hasShadow = [&](std::size_t tile) {
    return std::any_of(m_shadows.begin(), m_shadows.end(), [&](const Shadow& one) { return one.tile == tile; });
  };
  const Tile& from = m_tiles[shadow.tile];
  std::size_t best = kNone;
  float least = 0;
  for (const std::size_t i : from.neighbors) {
    if (!level.isThere(m_tiles[i].object) || hasShadow(i))
      continue;
    const float angle = Turn(shadow.body.yaw, YawTo(shadow.body.position, m_tiles[i].position));
    if (best == kNone || angle < least) {
      best = i;
      least = angle;
    }
  }
  if (best != kNone)
    return best;
  for (const std::size_t i : from.neighbors)
    for (const std::size_t j : m_tiles[i].neighbors)
      if (j != shadow.tile && level.isThere(m_tiles[j].object) && m_tiles[j].users == 0 && FlatSquare(from.position, m_tiles[j].position) < kFar) {
        jumps = true;
        return j;
      }
  return kNone;
}

void TileGame::JumpTo(Shadow& shadow, std::size_t tile) {
  constexpr float kSecondsPerSquare = 0.0625f;
  if (tile == kNone)
    return;
  shadow.before = shadow.goal;
  shadow.goal = tile;
  shadow.speed = kFast;
  shadow.jumps = true;
  shadow.jumping = std::max(FlatSquare(shadow.body.position, m_tiles[tile].position) * kSecondsPerSquare, Vexx::kStep);
}

// CStateChaseTarget::Update
void TileGame::Think(Shadow& shadow, const Level& level) {
  constexpr float kWait = 0.2f, kSharp = 0.5235988f, kNear = 0.25f * 0.25f;
  shadow.jumps = false;
  if (shadow.jumping > 0) {
    shadow.jumping -= Vexx::kStep;
    if (shadow.goal != kNone && !level.isThere(m_tiles[shadow.goal].object))
      shadow.goal = FindNearest(shadow.body.position, level);
    shadow.speed = shadow.goal != kNone && FlatSquare(shadow.body.position, m_tiles[shadow.goal].position) > kNear ? kFast : 0;
    return;
  }
  const bool isGone = shadow.tile != kNone && !level.isThere(m_tiles[shadow.tile].object);
  if (shadow.body.position[1] < m_height || (isGone && shadow.body.onGround) || shadow.body.IsHanging())
    return JumpTo(shadow, FindNearest(shadow.body.position, level));
  bool hasWaited = false;
  if (shadow.waiting >= 0) {
    shadow.waiting += Vexx::kStep;
    if (shadow.waiting < kWait)
      return;
    hasWaited = true;
    shadow.waiting = -1;
  }
  bool jumps = false;
  const std::size_t next = FindNext(shadow, level, jumps);
  if (next == kNone) {
    shadow.speed = 0;
    return;
  }
  if (jumps)
    return JumpTo(shadow, next);
  if (next == shadow.goal) {
    shadow.speed = kFast;
    return;
  }
  shadow.before = std::exchange(shadow.goal, next);
  shadow.speed = kFast;
  if (!hasWaited && shadow.before != kNone &&
      Turn(shadow.body.yaw, YawTo(m_tiles[shadow.before].position, m_tiles[next].position)) > kSharp) {
    shadow.waiting = 0;
    shadow.speed = kSlow;
  }
}

// A rotten tile may be there instead: it gives no point, and nobody can make it fall a second time. The links of a tile hide it as soon
// as Vexx stands on another one, which can be while his middle is still above the old one; so his points follow the same ground.
std::size_t TileGame::FindGround(const Level& level, const Footing& footing, const Vexx& body, bool isVexx) const {
  if (isVexx && level.groundOfVexx) {
    const auto found = std::find_if(m_tiles.begin(), m_tiles.end(), [ground = level.groundOfVexx()](const Tile& tile) { return tile.object == ground; });
    return found == m_tiles.end() ? kNone : static_cast<std::size_t>(found - m_tiles.begin());
  }
  return body.onGround && footing.tile != kNone && (isVexx || level.isThere(m_tiles[footing.tile].object)) ? footing.tile : kNone;
}

// The tile below him, and a point if he has just left one. Returns true if the left tile should fall.
bool TileGame::Follow(const Level& level, std::size_t playerIndex, Player& player, Footing& footing, const Vexx& body) {
  footing.tile = FindBelow(body.position);
  if (footing.tile != kNone)
    ++m_tiles[footing.tile].users;
  const std::size_t ground = FindGround(level, footing, body, playerIndex == 0);
  // CFallAwayPlatform::HandlePassengerEmbarks: once the returning player lands, clear his reservation.
  if (ground != kNone)
    for (Tile& tile : m_tiles)
      if (tile.reservedFor == playerIndex)
        tile.reservedFor.reset();
  bool shouldLeave = false;
  if (footing.ground != kNone && ground != footing.ground && ShowsPoints()) {
    // CFallAwayPlatform::HandlePassengerDisembarks: a tile kept for a returning player does not fall or score.
    if (!m_tiles[footing.ground].reservedFor) {
      ++player.points;
      shouldLeave = true;
    }
  }
  footing.ground = ground;
  return shouldLeave;
}

// CFallAwayPlatform::HandleCollisionFromActor: whoever falls past a tile and touches its side takes it with him, without a point.
void TileGame::TouchSides(const Level& level, Footing& footing, const Vexx& body) const {
  constexpr float kReach = 1 + vexx_body::kRadius + 0.02f, kLevel = 0.3f;
  const auto isBeside = [&](const Vector& tile) {
    const Vector way = body.position - tile;
    return std::fabs(way[0]) < kReach && std::fabs(way[2]) < kReach && std::fabs(way[1]) < kLevel;
  };
  if (level.rottenTiles) // CTriggeredPlatform::HandleCollisionFromActor
    for (const auto& [rotten, position] : level.rottenTiles())
      if (isBeside(position))
        level.letThrough(rotten);
  const auto touches = [&](const Tile& tile) { return !tile.reservedFor && isBeside(tile.position) && level.isThere(tile.object); };
  const auto found = std::find_if(m_tiles.begin(), m_tiles.end(), touches);
  const std::size_t now = found == m_tiles.end() ? kNone : static_cast<std::size_t>(found - m_tiles.begin());
  if (now != kNone && now != footing.beside)
    level.leave(found->object);
  footing.beside = now;
}

// Above a tile that nobody uses and is not reserved for another returning player. Nothing if there is none now.
std::optional<Vector> TileGame::Return(const Level& level, std::size_t playerIndex) {
  for (Tile& tile : m_tiles)
    if (tile.reservedFor == playerIndex)
      tile.reservedFor.reset();
  const auto found = std::find_if(m_tiles.begin(), m_tiles.end(), [&](const Tile& tile) {
    return tile.users == 0 && !tile.reservedFor && level.isThere(tile.object);
  });
  if (found == m_tiles.end())
    return std::nullopt;
  ++found->users;
  found->reservedFor = playerIndex;
  return found->position + Vector{0, kReturnsAbove, 0};
}

void TileGame::Step(const VexxSettings& settings, const Level& level, const Vexx& vexx) {
  for (Tile& tile : m_tiles)
    tile.users = 0;
  Follow(level, 0, m_vexx, m_footing, vexx);
  TouchSides(level, m_footing, vexx);
  for (Shadow& shadow : m_shadows)
    TouchSides(level, shadow, shadow.body);
  for (std::size_t i = 0; i < m_shadows.size(); ++i) {
    Shadow& shadow = m_shadows[i];
    const std::size_t before = shadow.ground;
    if (Follow(level, i + 1, shadow, shadow, shadow.body))
      level.leave(m_tiles[before].object);
  }
  AdvanceRound();

  int unused = 0; // the shadows never strike here
  MiniGame::Follow(m_fighter, vexx, unused);
  for (Shadow& shadow : m_shadows)
    MiniGame::Follow(shadow, shadow.body, unused);
  for (const Blow& blow : m_blows)
    for (Shadow& shadow : m_shadows)
      if (ShowsPoints() && Feels(shadow, blow) && Answer(settings, shadow, vexx)) { // he forgets where he wanted to go
        shadow.goal = shadow.before = kNone;
        shadow.speed = shadow.jumping = 0;
        shadow.waiting = -1;
      }
  m_blows.clear();

  const auto wait = [&](std::size_t playerIndex, Player& player, Footing& footing, const Vector& position) -> std::optional<Vector> {
    const auto place = ComesBack(player, IsOut(position)) ? Return(level, playerIndex) : std::nullopt;
    if (place) {
      player.outFor = -1;
      footing = {};
    }
    return place;
  };
  if (const auto place = wait(0, m_vexx, m_footing, vexx.position))
    m_return = place;
  for (std::size_t i = 0; i < m_shadows.size(); ++i) {
    Shadow& shadow = m_shadows[i];
    if (const auto place = wait(i + 1, shadow, shadow, shadow.body.position)) {
      const float yaw = shadow.body.yaw;
      shadow.body = Vexx();
      shadow.body.maxSpeed = Vexx::kMaxSpeedInSmallGame;
      shadow.body.position = *place;
      shadow.body.yaw = yaw;
      shadow.goal = shadow.before = kNone;
      shadow.speed = shadow.jumping = 0;
      shadow.waiting = -1;
    }
    if (shadow.outFor >= 0 && shadow.outFor > 1)
      continue; // far below
    VexxControls controls;
    if (ShowsPoints() && shadow.outFor < 0) {
      Think(shadow, level);
      controls.forward = shadow.speed;
      controls.jump = shadow.jumps;
      controls.jumpHeld = shadow.jumping > 0;
    }
    const float yaw = shadow.goal != kNone ? YawTo(shadow.body.position, m_tiles[shadow.goal].position) : shadow.body.yaw;
    shadow.body.Step(settings, level.solids, controls, yaw);
  }
  std::vector<MiniGame::Shadow*> players;
  players.reserve(m_shadows.size());
  for (Shadow& shadow : m_shadows)
    players.push_back(&shadow);
  HoldPlayers(vexx, players);
  SeparatePlayers(level.solids, vexx.position, players);
}

std::vector<std::size_t> TileGame::TakeReturningTiles() {
  std::vector<std::size_t> objects;
  if (IsOver() && !std::exchange(m_haveReturned, true))
    for (Tile& tile : m_tiles) {
      tile.reservedFor.reset();
      objects.push_back(tile.object);
    }
  return objects;
}

void TileGame::Update(const VexxSettings& settings, const Level& level, const Vexx& vexx, float seconds) {
  Repeat(seconds, [&] { Step(settings, level, vexx); });
}

} // namespace vexxed
