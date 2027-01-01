// Rex, the dog in the castle, for whom Vexx is a snack: he walks from room to room, and hunts Vexx when he is on the floor.
//
// The level tells him where Vexx is, see Hear. The rules follow Rex.cpp of Vexx Decompiled. docs/notes/creatures.md describes them.
#include "creature.hpp"
#include "creature_helpers.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace creature_helpers;

// HandleHey
void Creature::Hear(std::string_view message, const Prey* prey, bool isAboutVexx) {
  if (m_settings->species == Species::Sumo)
    return HearRound(message);
  if (IsMummy())
    return HearMummy(message, isAboutVexx);
  if (IsYabu())
    return HearOrder(message);
  if (IsLastYabu())
    return HearLastOrder(message);
  if (IsMonster())
    return HearMonster(message);
  if (m_settings->species != Species::Rex)
    return;
  Dog& dog = m_dog;
  if (message == "Approach: Entered") { // on a table or another high place where he can see him
    dog.isChasing = dog.mustChase = true;
  } else if (message == "Approach: Exited") {
    dog.mustChase = false;
  } else if (message == "Jump: Entered") { // near its edge
    dog.canJump = true;
  } else if (message == "Jump: Exited") {
    dog.canJump = false;
  } else if (message == "Floor") { // he came to the floor, or has left it
    dog.mustChase = false;
    dog.isOnFloor = !dog.isOnFloor;
    dog.forgetsIn = dog.isOnFloor ? -1.0f : 2.0f;
    if (dog.isOnFloor) {
      dog.hunts = true;
      dog.next = WayPoints::kNone;
      dog.mustGrowl = dog.mustGrowl || !dog.hasGrowled;
      dog.hasGrowled = true;
    }
  } else if (message == "intro_cinema") {
    dog.isAsleep = false;
    dog.isChasing = dog.mustChase = dog.isInScene = true;
  } else if (message == "ignore") {
    dog.isHeld = true;
  } else if (message == "getplayer") {
    constexpr float kFloor = 8;
    dog.isHeld = false;
    if (prey && prey->position[1] < kFloor)
      dog.mustGrowl = dog.hunts;
  } else if (message == "start_patrol") {
    dog.isAsleep = false;
  }
}

void Creature::TurnToPrey(const Prey& prey) {
  const float most = m_settings->turnSpeed.At(m_excitement) * kRadians * kStep;
  yaw += std::clamp(AngleTo(prey.position), -most, most);
}

// CRex::Navigate: a step on the way to this point. He looks for a new way when the point is another one.
void Creature::FollowWay(std::size_t goal) {
  constexpr float kPart = 0.4f; // of the angle, in each step
  Dog& dog = m_dog;
  if (dog.goal != goal || dog.way.empty()) {
    dog.way = m_ways->FindWay(m_ways->Nearest(position), goal);
    dog.goal = goal;
  }
  if (!dog.way.empty() && m_ways->IsAt(position, dog.way.front()))
    dog.way.erase(dog.way.begin());
  yaw += AngleTo((*m_ways)[dog.way.empty() ? goal : dog.way.front()].position) * kPart;
}

// ApproachPlayer: he goes as near as he can, and barks.
void Creature::BarkAtPrey(Context& context) {
  Dog& dog = m_dog;
  const std::size_t goal = m_ways->Nearest(context.prey->position);
  if (!m_ways->IsAt(position, goal)) {
    if (dog.isChasing) {
      FollowWay(goal);
      if (m_mode != CreatureMode::Patrol)
        Enter(CreatureMode::Patrol, context);
    }
    return TurnToPrey(*context.prey); // on the way as well
  }
  dog.isInScene = dog.isChasing = false;
  dog.next = dog.last = WayPoints::kNone;
  dog.way.clear();
  TurnToPrey(*context.prey);
  if (dog.canJump)
    return;
  dog.barksIn -= kStep;
  if (m_mode == CreatureMode::Bark)
    return;
  if (dog.barksIn <= 0) {
    dog.barksIn = Draw(context.random, 3, 5);
    Enter(CreatureMode::Bark, context);
  } else if (m_mode != CreatureMode::Idle) {
    Enter(CreatureMode::Idle, context);
  }
}

// JumpAtPlayer: he cannot reach him, but tries.
void Creature::JumpAtPrey(Context& context) {
  Dog& dog = m_dog;
  dog.jumpsIn -= kStep;
  if (m_ways->Nearest(position) != m_ways->Nearest(context.prey->position)) {
    dog.isChasing = true;
    return;
  }
  if (m_mode != CreatureMode::Jump && dog.jumpsIn <= 0) {
    dog.jumpsIn = Draw(context.random, 2, 3);
    Enter(CreatureMode::Jump, context);
  }
  TurnToPrey(*context.prey);
}

// ChasePlayer
void Creature::HuntPrey(Context& context) {
  constexpr float kBites = 10;
  const Prey& prey = *context.prey;
  if (!m_dog.isHeld) {
    if (m_mode != CreatureMode::Run)
      Enter(CreatureMode::Run, context);
    if (FlatDistance(prey.position, position) < kBites)
      return Enter(CreatureMode::Attack, context);
  }
  const std::size_t goal = m_ways->Nearest(prey.position);
  if (m_ways->Nearest(position) != goal)
    FollowWay(goal);
  else if (!m_dog.isHeld)
    TurnToPrey(prey);
  else if (m_mode != CreatureMode::Idle)
    Enter(CreatureMode::Idle, context);
}

// Patrol: from point to point by chance, but not back if there is another way
void Creature::WalkAround(Context& context) {
  Dog& dog = m_dog;
  if (dog.next == WayPoints::kNone) {
    dog.last = WayPoints::kNone;
    dog.next = m_ways->Nearest(position);
  }
  yaw += AngleTo((*m_ways)[dog.next].position) * 0.4f;
  if (m_ways->IsAt(position, dog.next)) {
    auto choices = (*m_ways)[dog.next].next;
    if (choices.size() > 1)
      std::erase(choices, dog.last);
    dog.last = dog.next;
    if (!choices.empty())
      dog.next = choices[std::min(static_cast<std::size_t>(Draw(context.random, 0, static_cast<float>(choices.size()))), choices.size() - 1)];
  }
  if (m_mode != CreatureMode::Patrol)
    Enter(CreatureMode::Patrol, context);
}

// AdvanceAttackMode: whoever is near his mouth is gone.
void Creature::Swallow(Context& context) {
  constexpr float kReach = 7.56f, kAll = 1000;
  TurnToPrey(*context.prey);
  if (m_clipEnded) // his settings give no time for it
    return Enter(CreatureMode::Patrol, context);
  if (!context.prey->isThere || m_parts.size() < 2 || Length(context.prey->position - position - Turned(m_parts[1])) >= kReach)
    return;
  Event event{Event::Kind::Hurt};
  event.amount = kAll;
  context.events.push_back(event);
}

bool Creature::AdvanceDog(Context& context) {
  Dog& dog = m_dog;
  const Prey* const prey = context.prey;
  if (!prey || !m_ways || m_ways->IsEmpty())
    return true;
  if (dog.forgetsIn >= 0 && (dog.forgetsIn -= kStep) < 0) {
    dog.hunts = dog.mustGrowl = dog.hasGrowled = false;
    dog.next = WayPoints::kNone;
  }
  if (m_mode == CreatureMode::Attack) {
    Swallow(context);
  } else if (m_mode == CreatureMode::Stunned || m_mode == CreatureMode::Growl) {
    if (m_isOver)
      Enter(CreatureMode::Run, context);
  } else if (!dog.isInScene && (dog.isAsleep || !prey->isThere)) {
    if (m_mode != CreatureMode::Idle)
      Enter(CreatureMode::Idle, context);
  } else if (!dog.isInScene && dog.mustGrowl) {
    if (std::fabs(AngleTo(prey->position)) >= 30 * kRadians) {
      TurnToPrey(*prey);
    } else {
      dog.mustGrowl = false;
      Enter(CreatureMode::Growl, context);
    }
  } else {
    if ((m_mode == CreatureMode::Bark || m_mode == CreatureMode::Jump) && m_isOver)
      Enter(CreatureMode::Idle, context);
    if (dog.mustChase || (dog.canJump && dog.isChasing)) {
      BarkAtPrey(context);
    } else if (dog.canJump) {
      JumpAtPrey(context);
    } else { // GuardRoom
      if (dog.isChasing) {
        dog.isChasing = false;
        dog.next = dog.last = WayPoints::kNone;
        dog.way.clear();
      }
      // GuardRoom: only who falls into his room can stun him. Once Vexx stands there it is too late, until he has left the room.
      if (dog.hunts)
        HuntPrey(context);
      else
        WalkAround(context);
      dog.canBeStunned = dog.hunts ? dog.canBeStunned && !context.prey->isOnGround : true;
    }
  }
  yaw = std::remainder(yaw, 2 * kPi);
  if (m_mode == CreatureMode::Run) { // else only his animation carries him
    constexpr float kFar = 10;
    m_excitement = 1;
    m_aim = position + Forward() * kFar;
  } else {
    m_aim.reset();
  }
  return true;
}

// HandleCollisionWithPlayer: whoever falls on him stuns him, once in each hunt.
void Creature::TouchDog(Context& context) {
  if (!context.prey->canBounce || !m_dog.canBeStunned || m_mode == CreatureMode::Stunned)
    return;
  m_dog.canBeStunned = false;
  Enter(CreatureMode::Stunned, context);
}

} // namespace vexxed
