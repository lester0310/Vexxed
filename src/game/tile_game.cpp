#include "tile_game.hpp"

#include "files/matrix.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kFast = 0.95f, kSlow = 0.1f; // the stick
constexpr float kReturnsAfter = 3, kReturnsAbove = 5;

float FlatSquare(const Vector& a, const Vector& b) {
  const float x = a[0] - b[0], z = a[2] - b[2];
  return x * x + z * z;
}

// As Vexx::yaw: 0 looks towards smaller z
float YawTo(const Vector& from, const Vector& to) { return std::atan2(from[0] - to[0], from[2] - to[2]); }

float Turn(float from, float to) { return std::fabs(std::remainder(to - from, 2 * 3.14159265f)); }
} // namespace

std::optional<TileGame> TileGame::Find(const LinkedLevel& level, int rounds) {
  constexpr float kNeighbor = 4.01f, kAboveGround = 0.6f; // the first one squared
  constexpr std::array kPoints{"VexxPoint1", "VexxPoint2", "VexxPoint3"};
  TileGame game;
  std::array<std::optional<Vector>, kPoints.size()> points;
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const auto& object = level.objects[i];
    if (SameName(object.type->code, "MiniGame: FallAwayReferee"))
      game.m_referee = i;
    else if (SameName(object.type->code, "MiniGame: FallAwayPlatform"))
      game.m_tiles.push_back({i, object.position, {}});
    for (std::size_t point = 0; point < kPoints.size(); ++point)
      if (SameName(object.name, kPoints[point]))
        points[point] = object.position;
  }
  if (game.m_referee == kNone || game.m_tiles.empty())
    return std::nullopt;
  for (std::size_t i = 0; i < game.m_tiles.size(); ++i)
    for (std::size_t j = 0; j < game.m_tiles.size(); ++j)
      if (i != j && FlatSquare(game.m_tiles[i].position, game.m_tiles[j].position) <= kNeighbor)
        game.m_tiles[i].neighbors.push_back(j);
  game.m_height = game.m_tiles[0].position[1];
  game.m_rounds = std::clamp(rounds, 0, 2);
  Vector middle{};
  for (const Tile& tile : game.m_tiles)
    middle = middle + tile.position * (1.0f / static_cast<float>(game.m_tiles.size()));
  for (int i = 0; i < 3 - game.m_rounds; ++i) {
    if (!points[static_cast<std::size_t>(i)])
      continue;
    Shadow shadow;
    shadow.body.position = *points[static_cast<std::size_t>(i)] + Vector{0, kAboveGround + 0.05f, 0};
    shadow.body.yaw = YawTo(shadow.body.position, middle);
    game.m_shadows.push_back(shadow);
  }
  return game;
}

void TileGame::Hear(std::string_view message) {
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

// The tile below him, and a point if he has just left one
void TileGame::Follow(Player& player, const Vexx& body) {
  player.tile = FindBelow(body.position);
  if (player.tile != kNone)
    ++m_tiles[player.tile].users;
  const std::size_t ground = body.onGround ? player.tile : kNone;
  if (player.ground != kNone && ground != player.ground && ShowsPoints())
    ++player.points;
  player.ground = ground;
}

// Above a tile that nobody uses. Nothing if there is none now
std::optional<Vector> TileGame::Return(const Level& level) {
  const auto found = std::find_if(m_tiles.begin(), m_tiles.end(), [&](const Tile& tile) { return tile.users == 0 && level.isThere(tile.object); });
  if (found == m_tiles.end())
    return std::nullopt;
  ++found->users;
  return found->position + Vector{0, kReturnsAbove, 0};
}

void TileGame::EndRound() {
  m_hasEnded = true;
  int most = 0, least = m_shadows.empty() ? 0 : m_shadows[0].points;
  for (const Shadow& shadow : m_shadows) {
    most = std::max(most, shadow.points);
    least = std::min(least, shadow.points);
  }
  m_last.isBest = m_vexx.points >= most;
  m_last.isLast = !m_last.isBest && m_vexx.points < least;
  m_last.isLastRound = m_shadows.size() <= 1;
  m_last.rounds = m_last.isLast ? 0 : m_rounds + 1;
  m_result = m_last;
}

void TileGame::Step(const VexxSettings& settings, const Level& level, const Vexx& vexx) {
  for (Tile& tile : m_tiles)
    tile.users = 0;
  if (m_isPlaying)
    m_time += Vexx::kStep;
  Follow(m_vexx, vexx);
  for (Shadow& shadow : m_shadows)
    if (const std::size_t before = shadow.ground; Follow(shadow, shadow.body), before != kNone && shadow.ground != before && ShowsPoints())
      level.leave(m_tiles[before].object);
  if (m_isPlaying && IsOver() && !m_hasEnded)
    EndRound();

  const auto wait = [&](Player& player, const Vector& position) -> std::optional<Vector> {
    if (!ShowsPoints())
      return std::nullopt;
    if (player.outFor < 0 && !IsOut(position))
      return std::nullopt;
    player.outFor = std::max(player.outFor, 0.0f) + Vexx::kStep;
    const auto place = player.outFor >= kReturnsAfter ? Return(level) : std::nullopt;
    if (place) {
      player.outFor = -1;
      player.tile = player.ground = kNone;
    }
    return place;
  };
  if (const auto place = wait(m_vexx, vexx.position))
    m_return = place;
  for (Shadow& shadow : m_shadows) {
    if (const auto place = wait(shadow, shadow.body.position)) {
      const float yaw = shadow.body.yaw;
      shadow.body = Vexx();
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
}

void TileGame::Update(const VexxSettings& settings, const Level& level, const Vexx& vexx, float seconds) {
  constexpr float kMost = 0.1f; // after a pause
  for (m_rest += std::min(seconds, kMost); m_rest >= Vexx::kStep; m_rest -= Vexx::kStep)
    Step(settings, level, vexx);
}

} // namespace vexxed
