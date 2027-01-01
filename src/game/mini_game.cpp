#include "mini_game.hpp"

#include "player/vexx_body.hpp"

#include <array>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kBody = 0.3f; // of the three balls that are the body of Vexx
constexpr std::array kHeights{-0.32f, -0.02f, 0.26f};

// AttackModeToAttackStrLevel; 0: it does not fight back
int StrengthOf(Vexx::Action action) { return action >= Vexx::Action::Slash1 && action <= Vexx::Action::Slash3 ? 1 : action == Vexx::Action::Uppercut ? 2 : 0; }

Vector NearestOnWay(const Vector& from, const Vector& to, const Vector& point) {
  const Vector way = to - from;
  const float length = Dot(way, way);
  return length > 0 ? from + way * std::clamp(Dot(point - from, way) / length, 0.0f, 1.0f) : from;
}
} // namespace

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
  // AssignRanks: the first shadow with the fewest points is the worst, or Vexx if he has fewer than all of them.
  m_worst.reset();
  if (m_last.isLast)
    m_worst = kVexxIsWorst;
  else
    for (std::size_t i = 0; i < count && !m_worst; ++i)
      if (GetShadow(i).points == least)
        m_worst = i + 1;
}

void MiniGame::HoldPlayers(const Vexx& vexx, const std::vector<Shadow*>& shadows) {
  if (!m_hasEnded)
    return;
  for (std::size_t i = 0; i < shadows.size(); ++i) {
    Shadow& shadow = *shadows[i];
    shadow.body.HoldAfterRound();
    if (m_worst == i + 1 && shadow.body.onGround && !shadow.body.IsDying()) {
      shadow.body.Lose();
      if (shadow.point != kNone)
        m_endedPoint = shadow.point;
      m_worst.reset();
    }
  }
  if (!vexx.onGround)
    return;
  if (m_worst == kVexxIsWorst) {
    m_killsVexx = !vexx.IsDying();
    m_worst.reset();
  }
  // IsFinished: GameIsOver() && player == m_vexx. The hold ends, whether he has won or lies dead.
  m_isFree = m_isFree || m_last.isLastRound;
}

void MiniGame::AdvanceRound() {
  if (!m_isPlaying)
    return;
  m_time += Vexx::kStep;
  if (IsOver() && !m_hasEnded)
    EndRound();
}

bool MiniGame::ComesBack(Player& player, bool isOut) {
  // At the end of a round CStateHold::Setup brings back at once whoever has fallen out. Who falls later comes back after 1 s, but only
  // when that was the last round (CMiniGameReferee::Update, GameIsOver): otherwise Vexx could never reach the heart that it has won.
  constexpr float kReturnsAfter = 3, kReturnsAfterGame = 1;
  if (!m_isPlaying || (player.outFor < 0 && !isOut))
    return false;
  player.outFor = std::max(player.outFor, 0.0f) + Vexx::kStep;
  if (!IsOver())
    return player.outFor >= kReturnsAfter;
  const bool fellBefore = player.outFor >= m_time - kRoundTime; // the end
  return fellBefore || (CountShadows() <= 1 && player.outFor >= kReturnsAfterGame);
}

void MiniGame::SeparatePlayers(const SolidWorld& solids, const Vector& vexxPosition, const std::vector<Shadow*>& shadows) {
  constexpr float kMinDist = 2 * kBody;
  constexpr float kHeight = 1.2f;
  const auto pushApart = [&](const Vector& a, const Vector& b, const Vector& velB, Vector& outA, Vector& outB) {
    if (std::fabs(a[1] - b[1]) >= kHeight)
      return false;
    const float dx = b[0] - a[0], dz = b[2] - a[2];
    const float dist = std::hypot(dx, dz);
    if (dist >= kMinDist)
      return false;
    const float nx = dist > 1e-4f ? dx / dist : 1.0f;
    const float nz = dist > 1e-4f ? dz / dist : 0.0f;
    const float half = (kMinDist - dist) * 0.5f;
    float px = nx * half, pz = nz * half;
    // Break exact 1D head-on collinearity so moving players slide around each other rather than deadlocking.
    const float speed = std::hypot(velB[0], velB[2]);
    if (speed > 1e-3f && velB[0] * nx + velB[2] * nz < 0 && std::fabs(velB[0] * nz - velB[2] * nx) < 0.05f * speed) {
      px += -nz * (0.15f * half);
      pz += nx * (0.15f * half);
    }
    outA[0] -= px;
    outA[2] -= pz;
    outB[0] += px;
    outB[2] += pz;
    return true;
  };

  Vector vexxPush{};
  bool pushedVexx = false;
  for (std::size_t i = 0; i < shadows.size(); ++i) {
    Shadow& a = *shadows[i];
    if (a.outFor >= 0 || a.body.IsDying()) // dead/fallen player does not collide
      continue;
    if (m_vexx.outFor < 0) {
      Vector shadowDelta{};
      if (pushApart(vexxPosition, a.body.position, a.body.velocity, vexxPush, shadowDelta)) {
        pushedVexx = true;
        a.body.Shove(solids, shadowDelta);
      }
    }
    for (std::size_t j = i + 1; j < shadows.size(); ++j) {
      Shadow& b = *shadows[j];
      if (b.outFor >= 0 || b.body.IsDying())
        continue;
      Vector deltaA{}, deltaB{};
      if (pushApart(a.body.position, b.body.position, b.body.velocity, deltaA, deltaB)) {
        a.body.Shove(solids, deltaA);
        b.body.Shove(solids, deltaB);
      }
    }
  }
  if (pushedVexx) {
    if (m_push)
      *m_push = *m_push + vexxPush;
    else
      m_push = vexxPush;
  }
}

// -- Blows -----------------------------------------------------------------------------------------------------------------

bool MiniGame::IsSlash(Vexx::Action action) { return action >= Vexx::Action::Slash1 && action <= Vexx::Action::Slash3; }
bool MiniGame::IsKnocked(Vexx::Action action) { return action == Vexx::Action::KnockedBack; }

AttackKind MiniGame::KindOf(Vexx::Action action) {
  using Action = Vexx::Action;
  switch (action) {
  case Action::Slash1: return AttackKind::Slash1;
  case Action::Slash2: return AttackKind::Slash2;
  case Action::Slash3: return AttackKind::Slash3;
  case Action::Uppercut: return AttackKind::Uppercut;
  case Action::FlareKick: return AttackKind::Kick;
  default: return AttackKind::None;
  }
}

bool MiniGame::TouchesBody(const Vector& body, const Vector& point, float radius) {
  const float reach = kBody + radius;
  return std::any_of(kHeights.begin(), kHeights.end(), [&](float height) {
    const Vector way = point - body - Vector{0, height, 0};
    return Dot(way, way) < reach * reach;
  });
}

bool MiniGame::Moves(Vexx::Action attack, bool& flies) {
  flies = attack == Vexx::Action::Slash3 || attack == Vexx::Action::Uppercut || attack == Vexx::Action::FlareKick;
  return flies || attack == Vexx::Action::Slash1 || attack == Vexx::Action::Slash2;
}

void MiniGame::Follow(Fighter& fighter, const Vexx& body, int& attacks) {
  fighter.time += Vexx::kStep;
  if (body.action == fighter.action)
    return;
  fighter.action = body.action;
  fighter.time = 0;
  fighter.attack = ++attacks;
}

// DetermineAttackResult. Two equal attacks count against both only if they began at almost the same time.
MiniGame::Outcome MiniGame::Compare(const Fighter& struck, const Fighter& attacker) {
  constexpr float kSameTime = 0.5f;
  const int own = StrengthOf(struck.action), other = StrengthOf(attacker.action);
  if (own == 0 || other == 0 || own < other)
    return Outcome::Works;
  if (own > other)
    return Outcome::Defended;
  return std::fabs(struck.time - attacker.time) < kSameTime ? Outcome::Both : Outcome::Works;
}

// KnockPlayerBack. The original scales the way of the third slash twice along x, and not at all along z.
Vector MiniGame::Throw(const Vexx& attacker, Vexx::Action attack) {
  constexpr float kWeak = 5, kKnockUp = 40, kUppercutKnock = 0.5f, kSlashKnock = 5; // the same for all referees
  constexpr float kFastest = 30;                                                     // of Vexx
  const Vector ahead = attacker.Forward();
  if (attack == Vexx::Action::Slash1 || attack == Vexx::Action::Slash2)
    return {ahead[0], kWeak, ahead[2]};
  const float away = attack == Vexx::Action::Uppercut ? kUppercutKnock : attack == Vexx::Action::Slash3 ? kSlashKnock : 1;
  const Vector speed = {ahead[0] * away, kKnockUp, ahead[2] * away};
  return speed * std::min(kFastest / std::max(Length(speed), 1.0f), 1.0f);
}

bool MiniGame::Feels(Shadow& shadow, const Blow& blow) {
  if (shadow.outFor >= 0 || shadow.struckBy == blow.number || !TouchesBody(shadow.body.position, NearestOnWay(blow.from, blow.to, shadow.body.position), blow.radius))
    return false;
  shadow.struckBy = blow.number;
  return true;
}

// NotifyOfPlayerDamage
bool MiniGame::Answer(const VexxSettings& settings, Shadow& shadow, const Vexx& vexx) {
  if (IsKnocked(shadow.body.action))
    return false;
  bool flies = false;
  switch (Compare(shadow, m_fighter)) {
  case Outcome::Both:
    m_knock = Knock{shadow.body.position, Throw(shadow.body, shadow.action)};
    shadow.body.Knock(settings, vexx.position, Throw(vexx, m_fighter.action));
    return true;
  case Outcome::Defended: m_knock = Knock{shadow.body.position, std::nullopt}; return false;
  case Outcome::Works: break;
  }
  if (!Moves(m_fighter.action, flies))
    return false;
  shadow.body.Knock(settings, vexx.position, flies ? std::optional(Throw(vexx, m_fighter.action)) : std::nullopt);
  return true;
}

} // namespace vexxed
