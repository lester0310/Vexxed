// The kinds whose rules are in the game, but whose models are only in the preview of the PS2 version: TikTok and Snuffle
//
// The rules follow TikTok.cpp and Snuffle.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

// ----- TikTok: when it sees Vexx or he strikes it, it lights itself, and runs at him. Only while it rests, blows hurt it -----

bool Creature::AdvanceTikTok(Context& context) {
  const Prey* const prey = context.prey;
  switch (m_mode) {
  case CreatureMode::Ignite:
    m_aim.reset();
    if (m_isOver)
      Enter(CreatureMode::Attack, context);
    return true;
  case CreatureMode::Attack:
    m_excitement = 1; // all of its speed comes from that
    if (!prey || !prey->isThere)
      EnterFirst({CreatureMode::Idle}, context);
    else if (m_isOver || Ignores(prey))
      EnterFirst({CreatureMode::Recover}, context);
    else
      FollowPrey(*prey);
    return true;
  case CreatureMode::Recover: m_aim.reset(); return false;
  default: return false;
  }
}

// HandleBeingHurt, when the blow did nothing
void Creature::WakeTikTok(Context& context) {
  if (m_mode != CreatureMode::Attack && m_mode != CreatureMode::Ignite && m_mode != CreatureMode::StunnedHigh)
    Enter(CreatureMode::Ignite, context);
}

// ----- Snuffle: stands before him, and draws him to its snout or blows him away -----

bool Creature::IsBlowing() const { return m_mode == CreatureMode::Suck || m_mode == CreatureMode::Blow; }

bool Creature::AdvanceSnuffle(Context& context) {
  if (!IsBlowing())
    return false;
  const Prey* const prey = context.prey;
  if (prey && prey->isThere) {
    FollowPrey(*prey);
    BlowAtPrey(*prey, context);
  }
  if (m_modeTime >= m_settings->breath.time)
    EnterFirst({CreatureMode::Idle}, context);
  return true;
}

// ApplySuckBlowForce. The original adds this to his way in each picture, and there are 60 in a second.
void Creature::BlowAtPrey(const Prey& prey, Context& context) const {
  const CreatureSettings::Breath& breath = m_settings->breath;
  const float distance = Length(prey.position - position);
  if (prey.passes || (breath.radius > 0 && distance > breath.radius) || std::fabs(AngleTo(prey.position)) >= breath.angle)
    return;
  const float part = breath.radius > 0 ? distance * distance / (breath.radius * breath.radius) : 0;
  const float most = breath.near + (breath.far - breath.near) * part;
  constexpr float kRises = 0.6f; // so much of the time
  const float now = breath.time > 0 ? std::min(m_modeTime / (breath.time * kRises), 1.0f) : 1;
  Event pulled{Event::Kind::Pulled};
  pulled.push = Direction(Flat(prey.position - position), {}) * (breath.force * most * now * (m_mode == CreatureMode::Suck ? -1.0f : 1.0f));
  context.events.push_back(pulled);
}

} // namespace vexxed
