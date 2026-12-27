// What happens to Vexx when something hurts him: he flinches or flies back, and dies without health. Also how he bounces off
// a creature's head. It follows HandleDamage, HandleFlinch and HandleKnocked in PlayerObject.cpp, and the functions named below.
#include "vexx.hpp"

#include "files/links.hpp"
#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

bool Vexx::CanBeHurt() const {
  // The rock closes around him, or the wings grow, where he took the power. In the original, a hit throws him out of it.
  return m_unhurtable <= 0 && !m_isProtected && !IsStone() && !IsGettingPower() && !IsDying() && health > 0 && action != Action::Celebrate;
}

void Vexx::Celebrate() {
  if (IsDying() || action == Action::Celebrate)
    return;
  velocity = {};
  lean = bank = bob = 0;
  Change(Action::Celebrate);
}

void Vexx::Jump(const VexxSettings& settings) {
  if (!IsDying() && action != Action::Celebrate)
    StartJump(settings, Action::Jump);
}

void Vexx::Balance(int side) {
  if (IsDying() || !onGround)
    return;
  velocity = {};
  lean = bank = bob = 0;
  if (action != Action::Idle)
    Change(Action::Idle);
  m_balance = side == 0 ? Clip::Balance : side > 0 ? Clip::BalanceRight : Clip::BalanceLeft;
  m_twitch.reset();
}

void Vexx::JumpHigh(const VexxSettings& settings) {
  if (IsDying() || action == Action::Celebrate)
    return;
  velocity = {};
  lean = bank = bob = 0;
  StartJump(settings, Action::HighJump);
}

// The mode NUDGED_INTENTIONAL: the jump button does not make him slower on his way up.
void Vexx::Throw(const Vector& speed) {
  if (IsDying() || action == Action::Celebrate || action == Action::Dangle || IsGettingPower())
    return;
  const Vector now = velocity + speed;
  if (speed[1] > 0) {
    m_wall.reset();
    lean = bank = bob = 0;
    StartInAir(Action::HighJump, now[1]);
    m_isBounce = true;
    m_mayKick = m_mayBlast = true;
    m_sinceJumpPressed = 1000;
  }
  velocity = now;
}

float Vexx::Size() const {
  constexpr float kShrinks = 4, kShrinkTime = 0.4f, kLeast = 0.01f; // from the links of wraithheart.atr
  if (action != Action::Celebrate || m_actionTime <= kShrinks)
    return 1;
  const float part = std::min((m_actionTime - kShrinks) / kShrinkTime, 1.0f);
  return 1 + (kLeast - 1) * part * part;
}

void Vexx::Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown) {
  if (CanBeHurt())
    TakeDamage(settings, source, damage, thrown);
}

void Vexx::Knock(const VexxSettings& settings, const Vector& source, const std::optional<Vector>& thrown) {
  if (IsDying() || IsSwimming() || health <= 0 || action == Action::Celebrate || IsGettingPower())
    return;
  TakeDamage(settings, source, 0, thrown);
  m_unhurtable = 0;
}

void Vexx::TakeDamage(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown) {
  health -= std::ceil(damage);
  m_unhurtable = settings.unhurtableTime;
  if (IsSwimming()) { // there he only loses health
    if (health <= 0)
      Change(Action::Drown);
    return;
  }
  m_pushTime = 0;
  if (health <= 0) {
    velocity = {0, std::min(velocity[1], 0.0f), 0};
    return Change(Action::Die);
  }
  if (thrown) {
    velocity = *thrown;
    if (HorizontalSpeed() > 0)
      yaw = YawOf(velocity * -1);
    onGround = false;
    m_isStuck = false;
    m_fallTime = 0;
    return Change(Action::KnockedBack);
  }
  const Vector way = position - source;
  const Vector away = Direction({way[0], 0, way[2]}, Forward() * -1);
  const bool fromBehind = Dot(Forward(), away) > 0;
  yaw = YawOf(fromBehind ? away : away * -1);
  velocity = away * settings.flinchSpeed;
  Change(fromBehind ? Action::Flinch : Action::FlinchBackwards);
}

// He jumps again, higher if the button is held.
void Vexx::Bounce(const VexxSettings& settings, bool isHigh) {
  constexpr float kPart = 0.75f;
  StartInAir(isHigh ? Action::HighJump : Action::DoubleJump, (isHigh ? settings.highJumpSpeed : settings.doubleJumpSpeed) * kPart);
  m_isBounce = true;
  m_mayKick = m_mayBlast = true;
  m_sinceJumpPressed = 1000;
}

void Vexx::HangAt(const Vector& place) {
  if (IsDying())
    return;
  m_wall.reset();
  velocity = {};
  onGround = false;
  if (action != Action::Dangle)
    Change(Action::Dangle);
  m_actionTime = 0;
  position = place;
}

// The part of HandleDamage that depends on the kind
bool Vexx::Harm(const VexxSettings& settings, const Vector& source, float damage, HarmKind kind, const std::function<float()>& chance) {
  if (IsDying() || action == Action::Celebrate || health <= 0)
    return false;
  const bool isFall = kind == HarmKind::Fall || kind == HarmKind::OtherFall;
  // Against these, neither the moment after a hit helps, nor to be made of stone, nor the protection of a link, which ends.
  if (isFall || kind == HarmKind::Squashed || kind == HarmKind::Crushed || kind == HarmKind::Quicksand)
    m_isProtected = false;
  else if (!CanBeHurt())
    return false;
  if (isFall && damage >= health) {
    health = 0;
    m_wall.reset();
    onGround = false;
    m_fallHeight = position[1];
    velocity = {0, std::min(velocity[1], 0.0f), 0};
    Change(Action::FallToDeath);
    return true;
  }
  const bool burns = kind == HarmKind::Fire || kind == HarmKind::Lava;
  if (kind == HarmKind::Crushed)
    damage = health;
  TakeDamage(settings, source, damage, std::nullopt);
  if (IsDying() || IsSwimming())
    return true;
  if (kind == HarmKind::Shock) {
    Shock();
  } else if (burns) { // SetupFireBounce
    const auto between = [&](float low, float high) { return low + (high - low) * chance(); };
    const float angle = chance() * 6.2831855f, speed = between(settings.leastBurnSpeed, settings.mostBurnSpeed);
    m_wall.reset();
    onGround = false;
    velocity = {std::sin(angle) * -speed, between(settings.leastBurnRise, settings.mostBurnRise), std::cos(angle) * -speed};
    Change(Action::Burn);
  }
  return true;
}

// The original has no code for this mode, only its animation. The speed comes from the links.
void Vexx::FakeRun(bool runs) {
  if (IsDying() || IsSwimming() || action == Action::Celebrate || runs == (action == Action::FakeRun))
    return;
  if (runs) {
    m_wall.reset();
    lean = bank = bob = 0;
    return Change(Action::FakeRun);
  }
  velocity = {0, velocity[1], 0};
  Change(onGround ? Action::Idle : Action::Fall);
}

void Vexx::Pose(std::string_view mode) {
  if (IsDying() || IsSwimming() || action == Action::Celebrate)
    return;
  if (SameName(mode, "idle")) {
    if (IsPosing())
      Change(onGround ? Action::Idle : Action::Fall);
    return;
  }
  const Action pose = SameName(mode, "open_doors") ? Action::OpenDoors
                      : SameName(mode, "gate_blast_start") ? Action::GateBlast
                      : SameName(mode, "powerup_finale") ? Action::Finale
                      : SameName(mode, "cinema_crouch") ? Action::SceneCrouch
                      : SameName(mode, "land_splat") ? Action::LandSplat
                                                     : Action::Idle;
  if (pose == Action::Idle || pose == action)
    return;
  m_wall.reset();
  velocity = {};
  lean = bank = bob = 0;
  Change(pose);
}

void Vexx::Shock() {
  if (IsSwimming() || IsDying())
    return;
  m_wall.reset();
  velocity = {0, std::min(velocity[1], 0.0f), 0};
  Change(Action::Shocked);
}

// The modes INHIBITOR_SHAKE and INHIBITOR_BREAK
void Vexx::Struggle(bool isStrong) {
  if (isStrong && !IsSuffering() && !IsSwimming()) {
    m_wall.reset();
    velocity = {0, std::min(velocity[1], 0.0f), 0};
    Change(Action::Struggle);
  } else if (!isStrong && action == Action::Struggle) {
    Change(onGround ? Action::Idle : Action::Fall);
  }
}

void Vexx::BreakFree() {
  if (action == Action::Struggle || !IsSuffering())
    Change(IsSwimming() || IsHanging() || IsOnWall() || IsOnPole() || IsOnBar() ? action : onGround ? Action::BreakFree : Action::Fall);
}

void Vexx::Push(const Vector& speed) {
  constexpr float kTime = 0.1f;
  m_push = speed;
  m_pushTime = kTime;
}

// GetShoved in actor_hierarchy_behavior_suite.cpp, and AdvanceBase in actor_collision_response.cpp
bool Vexx::Shove(const SolidWorld& world, const Vector& way) {
  constexpr float kLeast = 0.0316f, kMost = 1, kFree = 0.8f; // of the way: less, and he is crushed
  if (IsDying() || health <= 0)
    return false;
  m_shove = m_shove + way;
  if (!FindBodyHit(world, position, m_shove)) {
    position = position + m_shove;
    m_shove = {};
    return false;
  }
  if (Length(m_shove) < kLeast)
    return false;
  const Vector direction = Direction(m_shove, {}), start = position, speed = velocity;
  const float length = std::min(Length(m_shove), kMost);
  const auto wall = m_wall;
  m_shove = {};
  if (onGround && std::fabs(direction[1]) < kWalkable)
    MoveOnGround(world, direction * length); // also up a step
  else
    MoveInAir(world, direction * length);
  velocity = speed;
  m_wall = wall;
  return Dot(position - start, direction) < length * kFree;
}

// FlinchAdvance, KnockedBackAdvance, KnockedBackLandAdvance, KnockedBackGetupAdvance and DeathAdvance
void Vexx::Suffer(const VexxSettings& settings) {
  const float gravity = kGravity * settings.gravity * (IsStone() ? settings.stoneGravity : 1) * kStep;
  const float time = ClipTime(settings, CurrentClip(settings));
  const auto slowDown = [&](float seconds) {
    const float speed = HorizontalSpeed(), step = settings.flinchSpeed / seconds * kStep;
    const float left = speed > step ? (speed - step) / speed : 0;
    velocity = {velocity[0] * left, velocity[1], velocity[2] * left};
  };
  switch (action) {
  case Action::Flinch:
  case Action::FlinchBackwards:
    slowDown(settings.flinchTime);
    if (!onGround)
      velocity[1] -= gravity;
    if (m_actionTime >= time)
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  case Action::KnockedBack:
    velocity[1] -= gravity;
    break;
  case Action::KnockedBackLand:
    slowDown(settings.flinchTime);
    if (HorizontalSpeed() < 0.01f && m_actionTime >= time)
      Change(Action::GetUp);
    break;
  case Action::Dangle:
    velocity = {};
    if (m_actionTime > 0.1f) // it is gone
      Change(Action::Fall);
    break;
  case Action::Shocked:
  case Action::Struggle:
  case Action::BreakFree:
    velocity = {0, onGround ? 0 : velocity[1] - gravity, 0};
    if ((action == Action::BreakFree && m_actionTime >= time) || (action == Action::Shocked && m_actionTime >= settings.shockedTime))
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  case Action::Burn: // OnFireAdvance. TODO: the stick steers him
    velocity[1] -= gravity;
    if (onGround && m_actionTime > 0.1f)
      Change(Action::Idle);
    break;
  case Action::FakeRun: { // nobody forgets him: the longest run in the levels takes 2 seconds
    constexpr float kLongest = 2.5f;
    velocity[1] = onGround ? 0 : velocity[1] - gravity;
    if (m_actionTime > kLongest)
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  }
  case Action::OpenDoors:
  case Action::GateBlast:
  case Action::Finale:
  case Action::SceneCrouch: { // a link ends the others; the longest takes 8 seconds
    constexpr float kLongest = 12;
    velocity = {0, onGround ? 0 : velocity[1] - gravity, 0};
    if (m_actionTime >= (action == Action::OpenDoors ? time : kLongest))
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  }
  case Action::GetGlide: { // the links of Jinx_Power-Up.anm throw him up, and then he glides
    constexpr float kRises = 1.03333f, kRiseTime = 2.2f, kRiseSpeed = 10, kPushed = 2.96667f, kGlides = 3;
    velocity = {0, onGround ? 0 : velocity[1] - gravity, 0};
    if (m_actionTime >= kRises) {
      const float left = 1 - std::min((m_actionTime - kRises) / kRiseTime, 1.0f);
      velocity[1] = kRiseSpeed * left * left;
      onGround = false;
    }
    if (m_actionTime >= kPushed)
      velocity = velocity + Forward() * kRiseSpeed;
    if (m_actionTime >= kGlides)
      BeginGliding();
    break;
  }
  case Action::GetStone:
  case Action::GetSwim:
    velocity = {0, onGround ? 0 : velocity[1] - gravity, 0};
    if (m_actionTime >= time)
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  case Action::FallToDeath: { // the camera stays where it is
    constexpr float kFallsFor = 1.5f;
    velocity[1] -= gravity;
    hasDied = m_actionTime >= kFallsFor;
    break;
  }
  case Action::GetUp:
    velocity = {};
    if (m_actionTime >= time)
      Change(Action::Idle);
    break;
  default: // Die
    slowDown(settings.flinchTime);
    if (!onGround)
      velocity[1] -= gravity;
    hasDied = m_actionTime >= time + kWaitsDead;
    break;
  }
}

} // namespace vexxed
