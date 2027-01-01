// Blast Bugs: two that are near each other are joined by lightning, and try to have Vexx between them
//
// The rules follow BlastBug.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creatures.hpp"

#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr float kShockTime = 1.5f; // fShockedTime of Vexx

} // namespace

bool Creature::CanPair() const {
  return m_settings->species == Species::BlastBug && !IsHarmless() && health > 0 && !IsStunned() && m_mode != CreatureMode::Die;
}

// Only from behind, or from above, something hurts it.
bool Creature::HasShell(AttackKind attack, const Prey& prey) const {
  if (m_settings->species == Species::BoulderDasher) // only its belly is soft
    return attack != AttackKind::Pound || (m_mode != CreatureMode::Uncurl && m_mode != CreatureMode::Stunned);
  return m_settings->species == Species::BlastBug && attack != AttackKind::Pound && std::fabs(AngleTo(prey.position)) < kPi / 2;
}

bool Creature::AdvanceBug(Context& context) {
  const Prey* const prey = context.prey;
  switch (m_mode) {
  case CreatureMode::Approach:
    if (!prey || Ignores(prey)) // CBlastBug::AdvanceApproachMode: while he is in hit stun it still comes (its way back leads here)
      EnterFirst({CreatureMode::Return}, context);
    else if (m_aim = prey->position; m_isOver || (isPaired && FlatDistance(prey->position, position) < 1.5f))
      EnterFirst({CreatureMode::Flank}, context);
    return true;
  case CreatureMode::Flank:
    if (prey)
      m_aim = prey->position;
    if (m_modeTime > 0.5f)
      EnterFirst({CreatureMode::Approach}, context);
    return true;
  case CreatureMode::Attack: // it only stands there, and the lightning does the rest
    if (prey)
      m_aim = prey->position;
    if (m_modeTime > kShockTime + 0.1f)
      EnterFirst({CreatureMode::Patrol}, context);
    return true;
  default: return false;
  }
}

// AttemptToFormCircuit and the first part of Update
void Creatures::PairBugs(const SolidWorld& world, const Prey& prey, const std::vector<std::size_t>& near) {
  constexpr float kJoins = 7, kBreaks = 9, kClose = 3, kLightning = 0.5f, kFarFromMiddle = 5;
  using Mode = CreatureMode;
  const auto enter = [&](std::size_t number, std::initializer_list<Mode> modes) {
    Creature::Context context{&world, &prey, m_random, m_new};
    m_creatures[number].body.EnterFirst(modes, context);
    Collect(number);
  };
  const auto tell = [&](std::size_t number, Creature::Event event) {
    m_new.push_back(event);
    Collect(number);
  };
  for (const std::size_t i : near) {
    One& one = m_creatures[i];
    if (one.settings->species != Species::BlastBug || (one.partner != kNone && !one.leads))
      continue;
    Creature& a = one.body;
    if (one.partner == kNone) {
      if (!a.CanPair())
        continue;
      for (const std::size_t j : near) {
        One& other = m_creatures[j];
        if (i == j || other.partner != kNone || !other.body.CanPair() || Length(other.body.position - a.position) >= kJoins)
          continue;
        one.partner = j;
        other.partner = i;
        one.leads = a.isPaired = other.body.isPaired = true;
        Creature::Event event{Creature::Event::Kind::Says};
        event.name = "Electricute";
        tell(i, event);
        enter(j, {Mode::Approach});
        enter(i, {Mode::Approach});
        break;
      }
      continue;
    }

    const std::size_t j = one.partner;
    Creature& b = m_creatures[j].body;
    a.partner = b.position;
    b.partner = a.position;
    const Vector way = b.position - a.position;
    if (!a.CanPair() || !b.CanPair() || Length(way) > kBreaks) {
      for (const std::size_t each : {i, j}) {
        m_creatures[each].partner = kNone;
        m_creatures[each].leads = m_creatures[each].body.isPaired = false;
        if (m_creatures[each].body.CanPair())
          enter(each, {Mode::Patrol});
      }
      continue;
    }
    if (a.Mode() == Mode::Attack || b.Mode() == Mode::Attack) {
      if (a.ModeTime() < kShockTime)
        continue;
      Creature::Event hurt{Creature::Event::Kind::Hurt};
      hurt.amount = one.settings->touchDamage;
      hurt.isThrown = true;
      hurt.push = Direction(Flat(prey.position - a.position), {0, 0, 1}) * one.settings->throwsBack + Vector{0, one.settings->throwsUp, 0};
      tell(i, hurt);
      const float rest = a.Draw(m_random, one.settings->ignore);
      for (const std::size_t each : {i, j}) {
        m_creatures[each].body.Calm(rest);
        enter(each, {Mode::Patrol});
      }
      continue;
    }
    if (!prey.isThere || !prey.canBeHurt || prey.isInvincible || prey.passes)
      continue;
    // Is he in the lightning?
    const float along = std::clamp(Dot(prey.position - a.position, way) / std::max(Dot(way, way), 0.01f), 0.0f, 1.0f);
    const Vector beside = prey.position - a.position - way * along;
    const float height = std::max(std::fabs(beside[1]) - 0.4f, 0.0f); // he is not a ball
    if (Length(a.position + way * 0.5f - prey.position) < kFarFromMiddle && std::hypot(Length(Flat(beside)), height) < kLightning + 0.3f) {
      enter(i, {Mode::Attack});
      enter(j, {Mode::Attack});
      tell(i, {Creature::Event::Kind::Shocks});
      continue;
    }
    if (!a.Sees(&prey) && !b.Sees(&prey))
      continue;
    const bool areClose = FlatDistance(a.position, b.position) < kClose;
    for (const std::size_t each : {i, j}) {
      const Mode mode = m_creatures[each].body.Mode();
      m_creatures[each].body.m_excitement = 1;
      if (mode == Mode::Flank || mode == Mode::Return || mode == Mode::TurnAway)
        continue;
      if (areClose)
        enter(each, {Mode::Flank});
      else if (mode != Mode::Approach)
        enter(each, {Mode::Approach});
    }
  }
}

} // namespace vexxed
