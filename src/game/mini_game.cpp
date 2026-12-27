#include "mini_game.hpp"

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
