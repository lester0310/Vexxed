#include "creatures.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;

Creatures::One Creatures::Make(CreatureSettings settings, const Vector& position, float yaw) {
  auto kept = std::make_unique<CreatureSettings>(std::move(settings));
  Creature body(*kept, position, yaw, m_random);
  const Shown now = Now(body);
  return {std::move(kept), std::move(body), now, kNone, false};
}

std::size_t Creatures::Add(CreatureSettings settings, const Vector& position, float yaw) {
  m_creatures.push_back(Make(std::move(settings), position, yaw));
  return m_creatures.size() - 1;
}

void Creatures::Replace(std::size_t creature, CreatureSettings settings, const Vector& position, float yaw) {
  m_creatures[creature] = Make(std::move(settings), position, yaw);
}

void Creatures::LetDieForever(std::size_t creature) { m_creatures[creature].settings->returns = 0; }

Creatures::Shown Creatures::Show(std::size_t creature) const {
  const One& one = m_creatures[creature];
  const Shown now = Now(one.body);
  const float amount = m_waiting / Creature::kStep;
  return {one.last.position + (now.position - one.last.position) * amount,
          one.last.yaw + std::remainder(now.yaw - one.last.yaw, 2 * 3.14159265f) * amount, one.last.height + (now.height - one.last.height) * amount,
          one.last.pitch + (now.pitch - one.last.pitch) * amount};
}

void Creatures::MoveTo(std::size_t creature, const Vector& position) {
  One& one = m_creatures[creature];
  one.body.MoveTo(position);
  one.last = Now(one.body);
}

void Creatures::Carry(std::size_t creature, const Vector& way) {
  constexpr float kFar = 1, kHigh = 0.01f;
  Creature& body = m_creatures[creature].body;
  if (Length(way) > kFar || std::fabs(way[1]) > kHigh)
    MoveTo(creature, body.position + way);
  else
    body.Carry(way);
}

void Creatures::Collect(std::size_t creature) {
  for (const Creature::Event& event : m_new)
    m_events.push_back({event, creature});
  m_new.clear();
}

void Creatures::SetWays(const WayPoints* ways) {
  for (One& one : m_creatures)
    one.body.SetWays(ways);
}

const std::vector<Creatures::Event>& Creatures::Update(float seconds, const SolidWorld& world, const Prey* prey,
                                                       const std::function<bool(std::size_t)>& isActive) {
  constexpr float kFar = 50, kHighest = 20; // the original looks only at the height
  m_events.clear();
  std::vector<std::size_t> near;
  for (std::size_t i = 0; prey && i < m_creatures.size(); ++i) {
    One& one = m_creatures[i];
    const Vector way = prey->position - one.body.position;
    const bool isNear = one.settings->species == Species::Rex || one.settings->species == Species::Yabu || one.settings->species == Species::YabuMonster || one.settings->species == Species::LastYabu || one.body.IsMummy() || (Length(way) < kFar && (one.settings->flies || std::fabs(way[1]) < kHighest));
    if (!one.body.IsGone() && isNear && isActive(i)) {
      near.push_back(i);
    } else {
      one.body.EndCarry();
      one.last = Now(one.body);
    }
  }
  for (const Blow& blow : m_blows)
    for (const std::size_t i : near) {
      if (prey->isStabbing && i != m_struck)
        continue;
      m_creatures[i].body.Take(blow, *prey, m_random, m_new);
      if (const auto isSlash = [](const auto& event) { return event.kind == Creature::Event::Kind::Hit && event.attack == AttackKind::Slash1 && event.amount > 0; };
          std::any_of(m_new.begin(), m_new.end(), isSlash))
        m_struck = i;
      Collect(i);
    }
  m_blows.clear();
  for (const auto& [creature, damage] : m_burns)
    if (std::find(near.begin(), near.end(), creature) != near.end()) {
      m_creatures[creature].body.Burn(damage, m_random, m_new);
      Collect(creature);
    }
  m_burns.clear();
  m_waiting += seconds;
  while (m_waiting >= Creature::kStep) {
    m_waiting -= Creature::kStep;
    if (prey)
      PairBugs(world, *prey, near);
    LeadServants(near);
    for (const std::size_t i : near) {
      One& one = m_creatures[i];
      one.last = Now(one.body);
      one.body.Step(world, prey, m_random, m_new);
      Collect(i);
    }
    for (std::size_t a = 0; a < near.size(); ++a)
      for (std::size_t b = a + 1; b < near.size(); ++b) {
        One &one = m_creatures[near[a]], &other = m_creatures[near[b]];
        const bool arePair = one.partner == near[b] || other.partner == near[a]; // their lightning keeps them where they are
        if (!arePair && one.body.IsSolid() && other.body.IsSolid())
          Creature::KeepApart(one.body, other.body);
      }
  }
  return m_events;
}

} // namespace vexxed
