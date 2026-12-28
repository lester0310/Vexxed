// The boss Yabu in his first form, and the shadow wraiths that he makes.
//
// He never leaves his place on his own: he makes wraiths, sends them, and watches. When they are all beaten he screams, disappears and
// comes back at another point. The rules follow Yabu.cpp and bosses_cbasenormalyabu.s of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"
#include "creatures.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr int kRounds = 2, kLaterSummons = 3; // so often he makes wraiths in each round
constexpr int kFireballs = 4, kThrows = 2;
constexpr float kReach = 10; // nobody comes closer to him

} // namespace

// ----- Yabu -----

void Creature::HearOrder(std::string_view message) {
  Sorcerer& yabu = m_yabu;
  if (message == "SummonWraiths1")
    yabu.summonsRight = true;
  else if (message == "SummonWraiths2")
    yabu.summonsLeft = true;
  else if (message == "SummonShadowLegion")
    yabu.summonsLegion = true;
  else if (message == "GetVexx")
    yabu.hasSent = yabu.mustSend = true;
  else if (message == "skipcut2")
    yabu.mustEnd = true;
  else if (message.starts_with(kModeMessage))
    if (const CreatureMode mode = FindCreatureMode(message.substr(kModeMessage.size())); mode != m_mode && m_settings->Can(mode))
      yabu.ordered = mode;
}

void Creature::SetPoints(const std::array<Vector, kYabuPoints>& points) {
  if (!m_yabu.hasPoints) { // CNormalYabu1::Begin
    position[0] = points[0][0];
    position[2] = points[0][2];
  }
  m_yabu.points = points;
  m_yabu.hasPoints = true;
}

// GetReappearPoint: the point that is farthest from Vexx, or one next to it, but not where he is
Vector Creature::PlaceToReappear(Context& context) const {
  constexpr int kCount = static_cast<int>(kYabuPoints);
  const auto& points = m_yabu.points;
  const auto wrap = [](int point) { return (point + kCount) % kCount; };
  const auto by = [&](const Vector& place) { return [&place](const Vector& a, const Vector& b) { return Length(a - place) < Length(b - place); }; };
  const auto coin = [&] { return Happens(context.random, 0.5f) ? 1 : -1; };
  const int own = static_cast<int>(std::min_element(points.begin(), points.end(), by(position)) - points.begin());
  int next = own;
  if (context.prey)
    next = static_cast<int>(std::max_element(points.begin(), points.end(), by(context.prey->position)) - points.begin());
  next = wrap(next + std::min(static_cast<int>(Draw(context.random, 0, 3)), 2) - 1);
  if (next == own)
    next = wrap(next + coin());
  // The last scream must not be where the monster comes later.
  if (next == static_cast<int>(Sorcerer::kLastPoint) && m_yabu.left <= 0 && m_yabu.rounds == kRounds - 1) {
    const int way = coin();
    next = wrap(next + way);
    if (next == own)
      next = wrap(next - 2 * way);
  }
  return points[static_cast<std::size_t>(next)];
}

// With what he does when he leaves the mode of now
void Creature::ChangeYabu(CreatureMode mode, Context& context) {
  Sorcerer& yabu = m_yabu;
  if (m_mode == CreatureMode::SummonWraiths) {
    yabu.mustSend = yabu.mustSend || !m_clipEnded;
    if (yabu.left == 0) {
      yabu.fireballs = kFireballs;
      yabu.left = -1;
    }
  } else if (m_mode == CreatureMode::Point) {
    yabu.mustSend = yabu.mustSend || !yabu.hasSent;
    yabu.hasSent = false;
  } else if (m_mode == CreatureMode::Disappear) {
    yabu.hiddenFor = -1;
  }
  Enter(mode, context);
}

void Creature::EnterYabu(Context& context) {
  Sorcerer& yabu = m_yabu;
  m_aim.reset();
  switch (m_mode) {
  case CreatureMode::Disappear:
    if (yabu.hiddenFor < 0)
      yabu.hiddenFor = 0.5f;
    yabu.next = yabu.isBeaten ? yabu.points[Sorcerer::kLastPoint] : PlaceToReappear(context);
    break;
  case CreatureMode::Reappear: {
    position = {yabu.next[0], m_home[1], yabu.next[2]};
    const Vector out = Flat(position - m_ring.middle);
    yaw = std::atan2(out[0], out[2]); // he looks to the middle
    break;
  }
  case CreatureMode::Scream:
    yabu.mustVanish = true;
    yabu.hiddenFor = Draw(context.random, 1.5f, 2.5f);
    yabu.summoned = 0;
    break;
  case CreatureMode::SummonWraiths:
    m_aim = m_ring.middle;
    if (yabu.left < 0)
      yabu.left = yabu.summons;
    break;
  case CreatureMode::ThrowSmall:
    if (yabu.throws < 0)
      yabu.throws = kThrows;
    break;
  case CreatureMode::SummonWraithsToSelf: yabu.mustSend = true; break;
  case CreatureMode::Inhibit: m_heldFor = 0; break;
  default: break;
  }
}

// SpawnShadowWraiths: five in a row beside him. `side`: 1 is to his right
void Creature::SummonBeside(float side, Context& context) {
  constexpr int kCount = 5;
  constexpr float kNearest = 3, kAhead = 1.25f, kAbove = 0.1f;
  const Vector right{std::cos(yaw), 0, -std::sin(yaw)};
  Vector ahead = Forward();
  for (int i = 0; i < kCount; ++i) {
    ahead = ahead * kAhead; // the farthest are also farther in front of him
    Event event{Event::Kind::Summons};
    event.push = position + right * (side * (kNearest + static_cast<float>(i))) + ahead + Vector{0, kAbove, 0};
    event.amount = yaw;
    event.name = kWraithFile;
    context.events.push_back(event);
  }
  m_yabu.summoned += kCount;
}

// SpawnShadowLegion: twenty around the middle, who look at him
void Creature::SummonLegion(Context& context) {
  constexpr int kCount = 20;
  constexpr float kAbove = 0.1f;
  const Vector way = Flat(position - m_ring.middle);
  for (int i = 0; i < kCount; ++i) {
    const float angle = Draw(context.random, 0, 2 * kPi), distance = Draw(context.random, 3, 10);
    Event event{Event::Kind::Summons};
    event.push = Vector{m_ring.middle[0], position[1] + kAbove, m_ring.middle[2]} + Vector{std::sin(angle), 0, std::cos(angle)} * distance;
    event.amount = std::atan2(-way[0], -way[2]);
    event.name = kLegionFile;
    context.events.push_back(event);
  }
}

// TransformIntoMonsterYabu
void Creature::EndYabu(Context& context) {
  LetGo(context);
  context.events.push_back({Event::Kind::Died});
  Event event{Event::Kind::Becomes};
  event.push = m_yabu.points[Sorcerer::kLastPoint];
  context.events.push_back(event);
  m_isGone = true;
  context.events.push_back({Event::Kind::Gone});
}

bool Creature::AdvanceYabu(Context& context) {
  constexpr float kHolds = 1.25f, kThrowEvery = 6, kThrowVaries = 2, kFewLeft = 0.4f, kBeatenFor = 3;
  Sorcerer& yabu = m_yabu;
  const Prey* const prey = context.prey;
  if (std::exchange(yabu.mustEnd, false)) {
    Event call{Event::Kind::Calls};
    call.push = yabu.points[Sorcerer::kLastPoint];
    context.events.push_back(call);
    return EndYabu(context), true;
  }
  if (std::exchange(yabu.summonsRight, false)) {
    yabu.summoned = 0;
    SummonBeside(1, context);
    --yabu.left;
  }
  if (std::exchange(yabu.summonsLeft, false))
    SummonBeside(-1, context);
  if (std::exchange(yabu.summonsLegion, false))
    SummonLegion(context);
  if (const CreatureMode mode = std::exchange(yabu.ordered, CreatureMode::None); mode != CreatureMode::None)
    return ChangeYabu(mode, context), true;
  if (!prey)
    return true;
  if (IsHolding() && (prey->breaksFree || !prey->isThere || yabu.isBeaten))
    LetGo(context);
  if (!prey->isThere) {
    if (m_mode != CreatureMode::Victory)
      ChangeYabu(CreatureMode::Victory, context);
    return true;
  }

  const auto isIn = [&](std::initializer_list<CreatureMode> modes) { return std::find(modes.begin(), modes.end(), m_mode) != modes.end(); };
  const bool isBusy = isIn({CreatureMode::Inhibit, CreatureMode::Disappear, CreatureMode::Reappear, CreatureMode::Scream, CreatureMode::Victory,
                            CreatureMode::SummonWraiths, CreatureMode::SummonWraithsToSelf, CreatureMode::SummonWraithsToSelf2});
  if (!isBusy && !yabu.isBeaten && FlatDistance(prey->position, position) < kReach)
    return ChangeYabu(IsHolding() ? CreatureMode::Disappear : CreatureMode::Inhibit, context), true;
  const bool isWatching = m_mode == CreatureMode::Idle2 || m_mode == CreatureMode::Taunt;
  if (isWatching && yabu.left > 0 && yabu.summoned > 0 && static_cast<float>(yabu.servants) < kFewLeft * static_cast<float>(yabu.summoned))
    return ChangeYabu(CreatureMode::SummonWraiths, context), true;
  if (isWatching && yabu.throwsAlways && (yabu.throwsIn -= kStep) < 0 && m_mode == CreatureMode::Idle2) {
    yabu.throwsIn = kThrowEvery + Draw(context.random, -kThrowVaries, kThrowVaries);
    yabu.fireballs = 1;
    return ChangeYabu(CreatureMode::ThrowSmall, context), true;
  }

  const bool areAllBeaten = yabu.servants == 0 && yabu.left <= 0;
  switch (m_mode) {
  case CreatureMode::Idle:
    if (yabu.isBeaten && (yabu.beatenFor += kStep) > kBeatenFor)
      ChangeYabu(CreatureMode::SummonWraiths2, context);
    break;
  case CreatureMode::Idle2:
    m_aim = prey->position;
    if (areAllBeaten)
      ChangeYabu(CreatureMode::Scream, context);
    else if (prey->canBeHurt)
      yabu.canTaunt = true;
    else if (std::exchange(yabu.canTaunt, false)) // once after each hit
      ChangeYabu(CreatureMode::Taunt, context);
    break;
  case CreatureMode::Taunt:
  case CreatureMode::Point:
    m_aim = prey->position;
    if (m_clipEnded)
      ChangeYabu(CreatureMode::Idle2, context);
    break;
  case CreatureMode::Inhibit:
    m_aim = prey->position;
    if (m_modeTime > kHolds)
      ChangeYabu(CreatureMode::Disappear, context);
    break;
  case CreatureMode::SummonWraiths:
    if (m_clipEnded)
      ChangeYabu(CreatureMode::Point, context);
    break;
  case CreatureMode::Scream:
    if (!m_clipEnded)
      break;
    if (++yabu.rounds >= kRounds) { // HandleSummonDefeat
      yabu.isBeaten = true;
      LetGo(context);
      Event call{Event::Kind::Calls};
      call.push = yabu.points[Sorcerer::kLastPoint];
      context.events.push_back(call);
      Event event{Event::Kind::Says};
      event.name = "transform1";
      context.events.push_back(event);
    }
    ChangeYabu(CreatureMode::Disappear, context);
    break;
  case CreatureMode::Disappear:
    if (!m_clipEnded)
      break;
    m_isHidden = true;
    if ((yabu.hiddenFor -= kStep) < 0)
      ChangeYabu(CreatureMode::Reappear, context);
    break;
  case CreatureMode::Reappear:
    if (!m_clipEnded)
      break;
    if (yabu.isBeaten) {
      ChangeYabu(CreatureMode::Idle, context);
    } else if (!areAllBeaten) {
      ChangeYabu(CreatureMode::Idle2, context);
    } else if (!yabu.mustVanish) {
      ChangeYabu(CreatureMode::Scream, context);
    } else if (yabu.fireballs > 0) {
      ChangeYabu(CreatureMode::ThrowSmall, context);
    } else {
      yabu.mustVanish = false;
      ChangeYabu(CreatureMode::SummonWraiths, context);
    }
    break;
  case CreatureMode::ThrowSmall:
    m_aim = prey->position;
    if (!m_clipEnded)
      break;
    if (--yabu.throws > 0) {
      ChangeYabu(CreatureMode::ThrowSmall, context);
      break;
    }
    yabu.throws = -1;
    if (--yabu.fireballs <= 0 && !yabu.throwsAlways) {
      yabu.throwsAlways = true;
      yabu.summons = kLaterSummons;
    }
    ChangeYabu(CreatureMode::Disappear, context);
    break;
  case CreatureMode::BattleIntro:
    if (m_clipEnded)
      context.events.push_back({Event::Kind::Ended}); // the level lets him stand still then
    break;
  case CreatureMode::SummonWraiths2:
    if (m_clipEnded)
      ChangeYabu(CreatureMode::SummonWraithsToSelf, context);
    break;
  case CreatureMode::SummonWraithsToSelf2:
    if (m_clipEnded)
      EndYabu(context);
    break;
  default: break; // the level goes on
  }
  return true;
}

// ----- His wraiths -----

bool Creature::IsServant() const { return m_settings->species == Species::YabuWraith || m_settings->species == Species::YabuWraith2; }

void Creature::Serve(const Creature& yabu) {
  constexpr float kWaits = 10, kLegionWaits = 100; // seconds, if he does not send it
  m_ring = yabu.m_ring;
  m_home = m_ring.middle;
  m_servant.chest = yabu.Middle();
  m_servant.isWeak = yabu.IsLastYabu();
  Calm(m_settings->species == Species::YabuWraith ? kWaits : kLegionWaits);
}

void Creature::Send(Random& random) {
  if (std::exchange(m_servant.waits, false))
    m_servant.startsIn = Draw(random, 0, 1);
}

void Creature::EnterServant(Context& context) {
  if (m_mode == CreatureMode::Patrol)
    Calm(Draw(context.random, m_settings->ignore));
  if (m_mode != CreatureMode::Flank || !context.prey)
    return;
  // Past him, at least 30 degrees to the side
  constexpr float kWidest = 80 * kRadians, kNarrowest = 30 * kRadians, kFar = 100;
  const Vector way = Direction(Flat(context.prey->position - position), Forward());
  float angle = Draw(context.random, -kWidest, kWidest);
  if (std::fabs(angle) < kNarrowest)
    angle = angle < 0 ? -kNarrowest : kNarrowest;
  const float s = std::sin(angle), c = std::cos(angle);
  m_aim = position + Vector{c * way[0] + s * way[2], 0, c * way[2] - s * way[0]} * kFar;
}

// At the edge of the citadel it turns around.
void Creature::TurnBack(Context& context) {
  if (m_mode == CreatureMode::Flank)
    Enter(CreatureMode::Approach, context);
  else if (m_mode == CreatureMode::Patrol)
    m_aim = PlaceToPatrol(context.random);
}

bool Creature::AdvanceServant(Context& context) {
  constexpr float kDeep = 1, kFlanksFor = 10, kFadesFor = 1, kEdge = -5, kOutwards = 95 * kRadians;
  const Prey* const prey = context.prey;
  const bool isLegion = m_settings->species == Species::YabuWraith2;
  if (m_mode == CreatureMode::Die || !prey)
    return false;
  if (position[1] < m_ring.middle[1] - kDeep) { // it has fallen down
    health = 0;
    return Enter(CreatureMode::Die, context), true;
  }
  if (m_servant.startsIn >= 0 && (m_servant.startsIn -= kStep) < 0)
    return Enter(isLegion ? CreatureMode::Approach : CreatureMode::Patrol, context), true;
  if (isLegion) { // they leap into his chest
    if (m_mode == CreatureMode::Approach) {
      Prey chest = *prey;
      chest.position = m_servant.chest;
      m_aim = chest.position;
      Context other{context.world, &chest, context.random, context.events};
      if (LeapAtPrey(other)) {
        Event event{Event::Kind::Says};
        event.name = "BeginFade";
        context.events.push_back(event);
      }
    } else if (m_mode == CreatureMode::Attack && (m_opacity < 0.05f || m_modeTime > kFadesFor)) {
      m_isGone = true;
      context.events.push_back({Event::Kind::Gone});
    }
    return true;
  }
  switch (m_mode) {
  case CreatureMode::Idle:
    if (m_ignoring <= 0)
      Enter(CreatureMode::Approach, context);
    break;
  case CreatureMode::Patrol:
    if (m_ignoring <= 0 && prey->canBeHurt && prey->isThere)
      Enter(CreatureMode::Approach, context);
    else if (!m_aim || FlatDistance(*m_aim, position) < 0.5f)
      m_aim = PlaceToPatrol(context.random);
    break;
  case CreatureMode::Approach: {
    if (!prey->isThere)
      return Enter(CreatureMode::Patrol, context), true;
    m_aim = prey->position;
    const bool looksOut = std::fabs(AngleTo(m_ring.middle)) > kOutwards && EdgeDistance(position) > kEdge;
    if (LeapAtPrey(context) && looksOut) // it would leap over the edge
      Enter(CreatureMode::Flank, context);
    break;
  }
  case CreatureMode::Attack:
    if (onGround && m_modeTime > 0.1f) {
      velocity = {};
      Enter(CreatureMode::Patrol, context);
    }
    break;
  case CreatureMode::Flank:
    if (m_modeTime > kFlanksFor)
      Enter(CreatureMode::Approach, context);
    break;
  default: Enter(CreatureMode::Patrol, context); break;
  }
  return true;
}

// He counts those that live, and sends those that wait.
void Creatures::LeadServants(const std::vector<std::size_t>& near) {
  for (const std::size_t i : near) {
    if (!m_creatures[i].body.IsYabu() && !m_creatures[i].body.m_isAwake) // m_isAwake: his last form
      continue;
    auto& yabu = m_creatures[i].body.m_yabu;
    const bool mustSend = std::exchange(yabu.mustSend, false);
    yabu.servants = 0;
    for (const std::size_t other : near) {
      Creature& body = m_creatures[other].body;
      if (!body.IsServant() || body.IsHarmless())
        continue;
      ++yabu.servants;
      if (mustSend)
        body.Send(m_random);
      if (yabu.mustEnd) {
        body.m_isGone = true;
        m_new.push_back({Creature::Event::Kind::Gone});
        Collect(other);
      }
    }
  }
}

} // namespace vexxed
