// The first Sumo, on a round place in Timberdale. He fights like the other one, but instead of throwing rocks he pulls Vexx to himself,
// picks him up, strikes him and throws him out of the ring. Whoever is out of the ring three times loses. A board shows the rounds.
//
// Vexx can free himself from his hands with the stick, as from a HobbleTrod.
// The rules follow CSumo1 in Sumo.cpp of Vexx Decompiled.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr int kRounds = 3;
constexpr float kForNow = 2 * Creature::kStep; // this and the next step

Creature::Event Named(Creature::Event::Kind kind, std::string_view name) {
  Creature::Event event{kind};
  event.name = name;
  return event;
}

} // namespace

// IsSummoning
bool Creature::IsGrabbing() const {
  return m_mode == CreatureMode::SummonPrey || m_mode == CreatureMode::PickUp || m_mode == CreatureMode::Punch || m_mode == CreatureMode::Toss;
}

// CSumo1::Update: Vexx cannot be damaged during a round. Only the ring counts.
bool Creature::GuardsPrey() const { return m_settings->grabs && m_sumo.isFighting && !IsKnockedOut() && m_sumo.won < kRounds; }

void Creature::EnterFirstSumo(Context& context) {
  using Kind = Event::Kind;
  constexpr std::string_view kBoard[] = {"sumo_knockout1", "sumo_knockout2", "sumo_knockout3"};
  constexpr float kQuickly = 5;
  Wrestler& sumo = m_sumo;
  switch (m_mode) {
  case CreatureMode::SummonPrey:
    sumo.turnFactor = kQuickly;
    sumo.pulledFor = 0;
    break;
  case CreatureMode::PickUp:
    sumo.hasPrey = true;
    sumo.hasPunched = sumo.mustPunch = sumo.mustToss = false;
    velocity = {};
    break;
  case CreatureMode::Punch: // he turns his back to where he will throw him
    sumo.turnFactor = kQuickly;
    sumo.looksAt = m_ring.middle;
    break;
  case CreatureMode::FirstKnockout:
  case CreatureMode::SecondKnockout:
  case CreatureMode::Knockout:
    context.events.push_back(Named(Kind::Scores, kBoard[std::clamp(sumo.lost, 0, kRounds - 1)]));
    if (m_mode != CreatureMode::Knockout)
      context.events.push_back(Named(Kind::Says, m_mode == CreatureMode::FirstKnockout ? "StartScreenFade1" : "StartScreenFade2"));
    break;
  default: break;
  }
}

// True if that is all for this step
bool Creature::AdvanceFirstSumo(Context& context) {
  using Kind = Event::Kind;
  Wrestler& sumo = m_sumo;
  const Prey& prey = *context.prey;
  const auto say = [&](std::string_view name) { context.events.push_back(Named(Kind::Says, name)); };
  if (!prey.isThere) { // in the original, the whole level begins again
    if (sumo.isFighting || sumo.won > 0 || sumo.lost > 0) {
      sumo.won = sumo.lost = 0;
      sumo.mustReset = true;
      context.events.push_back({Kind::Restarts});
    }
    return true;
  }

  // Vexx is out of the ring.
  const bool hasScored = std::exchange(sumo.hasScored, false) && sumo.isFighting;
  if (hasScored) // CSumo1::HandleHey: with every "SumoScore" in a fight, also when the round is over already
    say("RemoveUserControl");
  if (hasScored && !IsKnockedOut() && m_mode != CreatureMode::Laugh) {
    constexpr std::string_view kBoard[] = {"player_knockout1", "player_knockout2", "player_knockout3"};
    context.events.push_back(Named(Kind::Scores, kBoard[std::clamp(sumo.won, 0, kRounds - 1)]));
    ++sumo.won;
    sumo.hasPrey = false;
    velocity = {};
    Enter(CreatureMode::Laugh, context); // when he laughs for the third time, his links kill Vexx
    return true;
  }
  if (sumo.hasPrey && prey.breaksFree) {
    sumo.hasPrey = sumo.hasHit = sumo.approachesNext = sumo.mayBounce = false;
    sumo.stopsFor = 0;
    say("PlayerBrokeFree");
    Enter(CreatureMode::Taunt, context);
  }

  switch (m_mode) {
  case CreatureMode::Taunt:
    if (m_clipEnded)
      sumo.mayBounce = true;
    return false;
  case CreatureMode::Laugh:
    if (m_clipEnded) {
      Event won{Kind::WonRound};
      won.amount = sumo.won >= kRounds ? 1.0f : 0.0f;
      context.events.push_back(won);
      Enter(CreatureMode::Idle, context);
      sumo.isFighting = false;
    }
    return true;
  case CreatureMode::SummonPrey: { // AdvanceSummonPlayerMode
    constexpr float kWaits = 1.5f, kRate = 0.525f, kReach = 3;
    sumo.looksAt = prey.position;
    if (m_modeTime >= kWaits) {
      sumo.pulledFor += kStep;
      sumo.stopsFor = kForNow;
      if (prey.isHanging) {
        context.events.push_back({Kind::Loosens});
        break;
      }
      Event pulled{Kind::Pulled};
      pulled.push = Direction(Flat(prey.position - position), {}) * (m_settings->pulls * sumo.pulledFor * kRate);
      context.events.push_back(pulled);
      if (FlatDistance(prey.position, position) < kReach) {
        // CSumo1::ExitSummonPlayerMode starts the wait for the next pull on every way out, also when Vexx then breaks free.
        sumo.summonIn = m_settings->summonEvery + Draw(context.random, -m_settings->summonVaries, m_settings->summonVaries);
        Enter(CreatureMode::PickUp, context);
      } else if (sumo.pulledFor > m_settings->pullsFor) {
        sumo.summonIn = m_settings->summonEvery + Draw(context.random, -m_settings->summonVaries, m_settings->summonVaries);
        Enter(CreatureMode::Approach, context);
      }
    }
    break;
  }
  case CreatureMode::PickUp:
    sumo.stopsFor = kForNow;
    if (m_clipEnded)
      Enter(CreatureMode::Punch, context);
    break;
  case CreatureMode::Punch:
    sumo.stopsFor = kForNow;
    sumo.sincePunch += kStep;
    if (std::exchange(sumo.mustPunch, false)) {
      sumo.hasPunched = true;
      sumo.sincePunch = 0;
    }
    if (m_modeTime > m_settings->punchesFor)
      Enter(CreatureMode::Toss, context);
    break;
  case CreatureMode::Toss:
    if (sumo.hasPrey)
      sumo.stopsFor = kForNow;
    if (sumo.hasPrey && (std::exchange(sumo.mustToss, false) || m_clipEnded)) {
      // GivePlayerThrowVelocity in sumo.atr has both speeds. The original takes the first one along both axes.
      constexpr float kBack = 5, kUp = 15;
      const Vector back = Forward() * -1;
      Event tossed{Kind::Tossed};
      tossed.push = {std::copysign(kBack, back[0]), kUp, std::copysign(kBack, back[2])};
      context.events.push_back(tossed);
      say("ThrowPlayer");
      sumo.hasPrey = false;
      sumo.stopsFor = 0;
    }
    if (m_clipEnded) {
      sumo.hasHit = true;
      sumo.summonIn = m_settings->summonEvery + Draw(context.random, -m_settings->summonVaries, m_settings->summonVaries);
      Enter(CreatureMode::Taunt, context);
    }
    break;
  case CreatureMode::FirstKnockout:
  case CreatureMode::SecondKnockout:
  case CreatureMode::Knockout:
    if (m_clipEnded && m_clipSpeed > 0) { // he stays like that until his links put him back
      m_clipSpeed = 0;
      const bool isLast = m_mode == CreatureMode::Knockout;
      Event lost{Kind::LostRound};
      lost.amount = isLast ? 1.0f : 0.0f;
      context.events.push_back(lost);
      if (isLast)
        context.events.push_back({Kind::Ended});
      else
        say(m_mode == CreatureMode::FirstKnockout ? "EndRound1" : "EndRound2");
    }
    return true;
  default: return false;
  }
  TurnSumo();
  return true;
}

} // namespace vexxed
