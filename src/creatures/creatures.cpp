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
  return {std::move(kept), std::move(body), now, kNone, false, Brood::None, {}};
}

std::size_t Creatures::Add(CreatureSettings settings, const Vector& position, float yaw) {
  m_creatures.push_back(Make(std::move(settings), position, yaw));
  return m_creatures.size() - 1;
}

void Creatures::Replace(std::size_t creature, CreatureSettings settings, const Vector& position, float yaw) {
  One& one = m_creatures[creature];
  const Brood brood = one.brood;
  std::vector<Brood> unborn = std::move(one.unborn);
  Creature::Route route = one.body.GetRoute();
  one = Make(std::move(settings), position, yaw);
  one.brood = brood;
  one.unborn = std::move(unborn);
  one.body.SetRoute(std::move(route));
}

void Creatures::LetDieForever(std::size_t creature) { m_creatures[creature].settings->returns = 0; }

Creatures::Shown Creatures::Show(std::size_t creature) const {
  const One& one = m_creatures[creature];
  const Shown now = Now(one.body);
  const float amount = m_waiting / Creature::kStep;
  return {one.last.position + (now.position - one.last.position) * amount,
          one.last.yaw + std::remainder(now.yaw - one.last.yaw, 2 * 3.14159265f) * amount, one.last.height + (now.height - one.last.height) * amount,
          one.last.pitch + (now.pitch - one.last.pitch) * amount, one.last.lean + (now.lean - one.last.lean) * amount};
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
  using Kind = Creature::Event::Kind;
  const One& one = m_creatures[creature];
  for (const Creature::Event& event : m_new) {
    if (event.kind == Kind::Splits) {
      Split(creature);
      continue;
    }
    if (event.kind == Kind::Died && one.settings->species == Species::MiniGooBeast) // EnterDieMode
      Lose(one.brood);
    m_events.push_back({event, creature});
  }
  m_new.clear();
}

// CGooBeast::HandleAttackFromPlayer. Its numbers -1 and -2 are Extra and First.
void Creatures::Split(std::size_t creature) {
  One& mother = m_creatures[creature];
  const auto let = [&](Brood brood) {
    mother.unborn.push_back(brood);
    m_events.push_back({{Creature::Event::Kind::Splits}, creature});
  };
  if (m_extra > kMostExtra)
    return let(mother.brood);
  let(mother.brood == Brood::Extra ? Brood::Extra : Brood::First);
  let(Brood::Extra);
  ++m_extra;
}

Creatures::Brood Creatures::TakeUnborn(std::size_t mother) {
  auto& unborn = m_creatures[mother].unborn;
  if (unborn.empty())
    return Brood::None;
  const Brood first = unborn.front();
  unborn.erase(unborn.begin());
  return first;
}

void Creatures::Raise(std::size_t creature, Brood brood) {
  m_creatures[creature].brood = brood;
  LetDieForever(creature);
}

void Creatures::SetWays(const WayPoints* ways) {
  for (One& one : m_creatures)
    one.body.SetWays(ways);
}

void Creatures::CommandTo(std::size_t creature, const Vector& point) {
  m_creatures[creature].body.CommandTo(point, m_random, m_new);
  Collect(creature);
}

const std::vector<Creatures::Event>& Creatures::Update(float seconds, const SolidWorld& world, const Prey* prey,
                                                       const std::function<bool(std::size_t)>& isActive) {
  constexpr float kHighest = 20; // HasReachablePlayer: only the height matters
  m_events.clear();
  for (One& one : m_creatures)
    if (!one.body.IsGone())
      one.last.position = one.last.position + one.body.RideGround(world);
  std::vector<std::size_t> near;
  for (std::size_t i = 0; prey && i < m_creatures.size(); ++i) {
    One& one = m_creatures[i];
    const Vector way = prey->position - one.body.position;
    const bool isNear = one.settings->species == Species::Rex || one.settings->species == Species::Yabu || one.settings->species == Species::YabuMonster || one.settings->species == Species::LastYabu || one.body.IsMummy() || one.body.AlwaysUpdates() || std::fabs(way[1]) <= kHighest;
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
  std::erase_if(m_burns, [&](const Burnt& burnt) {
    if (std::find(near.begin(), near.end(), burnt.creature) == near.end())
      return m_creatures[burnt.creature].body.IsGone(); // one that is far away or hidden feels it when it comes
    m_creatures[burnt.creature].body.Burn(burnt.damage, m_random, m_new);
    Collect(burnt.creature);
    return true;
  });
  m_waiting += seconds;
  while (m_waiting >= Creature::kStep) {
    m_waiting -= Creature::kStep;
    if (prey && !m_brainDead)
      PairBugs(world, *prey, near);
    if (!m_brainDead)
      LeadServants(near);
    for (const std::size_t i : near) {
      One& one = m_creatures[i];
      one.last = Now(one.body);
      if (m_brainDead)
        one.body.Rest(world, prey, m_random, m_new);
      else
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

void Creatures::Burn(std::size_t creature, float damage) {
  const auto waiting = std::find_if(m_burns.begin(), m_burns.end(), [&](const Burnt& burnt) { return burnt.creature == creature; });
  if (waiting != m_burns.end())
    waiting->damage += damage;
  else
    m_burns.push_back({creature, damage});
}

void Creatures::Push(std::size_t creature, const Vector& speed) {
  Vector& velocity = m_creatures[creature].body.velocity;
  velocity = velocity + speed;
}

} // namespace vexxed
