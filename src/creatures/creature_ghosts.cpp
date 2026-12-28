// Whisper and Snicker: ghosts that nobody sees until they appear in front of Vexx, scare him and fly through him
//
// The rules follow Whisper.cpp of Vexx Decompiled. docs/notes/creatures.md describes them. The links of the creature change how
// much is seen of it, when it says one of the names "Appear", "Vanish", "VanishFast" and "VanishStunned".
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

namespace {

constexpr float kHurtsFrom = 0.4f; // so much must be seen of it

Vector TurnedBy(const Vector& v, float angle) {
  const float s = std::sin(angle), c = std::cos(angle);
  return {c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]};
}

} // namespace

bool Creature::IsGhost() const { return m_settings->species == Species::Whisper || m_settings->species == Species::Snicker; }

bool Creature::IsDangerousGhost() const {
  return m_mode == CreatureMode::Attack || m_mode == CreatureMode::SwoopAttack || (m_mode == CreatureMode::FadeAway && m_opacity > kHurtsFrom);
}

void Creature::EnterGhost(CreatureMode before, Context& context) {
  if (before == CreatureMode::FadeAway && Leans())
    lean = 0;
  const auto say = [&](std::string_view name) {
    Event event{Event::Kind::Says};
    event.name = name;
    context.events.push_back(event);
  };
  const Prey* const prey = context.prey;
  switch (m_mode) {
  case CreatureMode::Patrol:
    m_isHidden = true;
    m_opacity = 0;
    m_aim.reset();
    break;
  case CreatureMode::Alert: say("Appear"); break;
  case CreatureMode::Attack:
    if (prey && m_settings->species == Species::Whisper) {
      constexpr float kBeyond = 15;
      m_aim = prey->position + Direction(prey->position - position, Forward()) * kBeyond;
      (*m_aim)[1] = prey->position[1];
    }
    m_isLunging = false;
    break;
  case CreatureMode::FadeAway:
    say(m_wasStopped ? "VanishFast" : "Vanish");
    m_wasStopped = false;
    m_aim = position + Forward() * 25;
    break;
  case CreatureMode::Die: say("VanishStunned"); break;
  default: break;
  }
}

// It appears where the camera looks, so that the player sees it. Follows the 3D camera forward first, with a level fallback if the floor blocks it.
void Creature::AppearNear(Context& context) {
  const Prey& prey = *context.prey;
  constexpr float kAside = 45 * kRadians, kRadius = 0.1f;
  const auto tryDirection = [&](const Vector& base) {
    for (const float angle : {0.0f, kAside, -kAside}) {
      const Vector way = TurnedBy(base, angle) * m_settings->attackDistance;
      if (context.world->FindHit(prey.position, way, kRadius))
        continue;
      Vector place = prey.position + way;
      if (const float most = m_settings->patrolHeight.At(m_excitement); most > 0)
        place[1] = std::clamp(place[1], m_home[1] - most, m_home[1] + most);
      position = place;
      velocity = {};
      yaw += AngleTo(prey.position);
      Enter(CreatureMode::Alert, context);
      return true;
    }
    return false;
  };
  if (tryDirection(prey.view))
    return;
  if (prey.view[1] != 0)
    tryDirection(Direction(Flat(prey.view), {0, 0, -1}));
}

bool Creature::AdvanceGhost(Context& context) {
  const Prey* const prey = context.prey;
  if (Leans()) { // CSnicker::Update: always to the same side, the more it must turn
    constexpr float kMost = 45 * kRadians, kLean = 5 * kRadians * kStep, kBack = 35 * kRadians * kStep;
    if (m_mode == CreatureMode::FadeAway)
      lean = std::min(lean + kBack, 0.0f);
    else if ((m_mode == CreatureMode::SwoopAttack || m_mode == CreatureMode::Attack) && m_aim)
      lean = std::max(lean - std::min(std::fabs(AngleTo(*m_aim)), kLean), -kMost);
  }
  if (m_wasStopped && !m_isHidden && m_mode != CreatureMode::FadeAway && m_mode != CreatureMode::Die) { // by a wall
    Enter(CreatureMode::FadeAway, context);
    return true;
  }
  switch (m_mode) {
  case CreatureMode::Patrol:
    if (IsOutside(position, m_settings->patrol, true))
      position = m_home;
    m_aim.reset();
    if (m_modeTime >= m_left && prey && prey->canBeHurt && !Ignores(prey))
      AppearNear(context);
    break;
  case CreatureMode::Alert:
    if (prey)
      m_aim = prey->position;
    if (m_isOver)
      Enter(m_settings->species == Species::Snicker ? CreatureMode::SwoopAttack : CreatureMode::Attack, context);
    break;
  case CreatureMode::SwoopAttack:
    if (prey)
      m_aim = prey->position;
    if (m_isOver)
      Enter(CreatureMode::Attack, context);
    break;
  case CreatureMode::Attack: {
    const bool isWhisper = m_settings->species == Species::Whisper;
    if ((isWhisper ? m_clipEnded : m_isOver) || !prey || !prey->canBeHurt) {
      Enter(CreatureMode::FadeAway, context);
    } else if (!isWhisper && m_isLunging) {
      m_isLunging = m_aim && Length(*m_aim - position) > 0.5f;
    } else if (!isWhisper) {
      m_aim = prey->position;
      if (FlatDistance(prey->position, position) < 2 && std::fabs(AngleTo(prey->position)) < 30 * kRadians) {
        m_aim = prey->position + Direction(prey->position - position, Forward()) * 2.5f;
        m_isLunging = true;
      }
    }
    break;
  }
  case CreatureMode::FadeAway:
    m_wasStopped = false;
    if (m_opacity < 0.001f) {
      Calm(Draw(context.random, m_settings->ignore));
      Enter(CreatureMode::Patrol, context);
    }
    break;
  case CreatureMode::Die: return false;
  default: Enter(CreatureMode::Patrol, context); break;
  }
  return true;
}

} // namespace vexxed
