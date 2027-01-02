// What happens to Vexx when something hurts him: he flinches or flies back, and dies without health. Also how he bounces off
// a creature's head. It follows HandleDamage, HandleFlinch and HandleKnocked in PlayerObject.cpp, and the functions named below.
#include "vexx.hpp"

#include "files/links.hpp"
#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace vexxed {

using namespace vector_math;
using namespace vexx_body;

bool Vexx::CanBeHurt() const {
  // The rock closes around him, or the wings grow, where he took the power. In the original, a hit throws him out of it.
  return !isInvincible && !IsFlying() && !SeemsHurt();
}

bool Vexx::SeemsHurt() const {
  return m_unhurtable > 0 || m_isProtected || m_isGuarded || IsStone() || IsGettingPower() || IsDying() || health <= 0 || action == Action::Celebrate;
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

constexpr std::pair<std::string_view, Clip> kSeats[] = {
    {"sundial_idle", Clip::Balance}, {"breakout_lean_left", Clip::LeanLeft}, {"breakout_lean_right", Clip::LeanRight},
    {"beast_get_on", Clip::GetOnCannon}, {"beast_idle", Clip::SitAtCannon}, {"beast_bumpback", Clip::CannonRecoil}};

bool Vexx::Sit(std::string_view mode) {
  const auto seat = std::find_if(std::begin(kSeats), std::end(kSeats), [&](const auto& one) { return SameName(one.first, mode); });
  if (seat == std::end(kSeats) || IsDying())
    return false;
  m_seat = seat->second;
  return true;
}

void Vexx::Rest() {
  velocity = {};
  lean = bank = bob = 0;
  if (action != Action::Idle)
    Change(Action::Idle);
  onGround = true;
  m_twitch.reset();
  m_isSeated = true;
  m_balance = m_seat ? m_seat : Clip::Balance;
}

std::string_view Vexx::SeatMode() const {
  if (!m_isSeated || !m_seat)
    return {};
  return std::find_if(std::begin(kSeats), std::end(kSeats), [&](const auto& one) { return one.second == *m_seat; })->first;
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
  if (IsDying() || action == Action::Celebrate || IsDangling() || IsGettingPower())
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

// HandleFootSphereCollision: a long fall hurts, unless a link protects him. He does not
// flinch, because landing has its own animation.
void Vexx::EndLife(float after) {
  fadesOut = m_actionTime >= after;
  (action == Action::Drown ? hasDrowned : hasDied) = m_actionTime >= after + kWaitsDead;
}

void Vexx::HurtByFall(const VexxSettings& settings, float fallTime) {
  constexpr float kLeastTime = 1, kMostDamage = 4;
  if (fallTime < kLeastTime || m_landingSpeed >= settings.hurtingFallSpeed || m_isProtected || m_isGuarded || IsDying() || health <= 0)
    return;
  health -= std::floor(std::min(fallTime, kMostDamage));
  m_taken = Taken{HarmKind::Fall, health};
  m_unhurtable = settings.unhurtableTime;
  if (health <= 0) {
    velocity = {};
    Change(Action::DieSquashed);
  }
}

// ShouldDoWallKnockback. The least speed is that of running, so rounding must not decide.
bool Vexx::RunsIntoWall(const VexxSettings& settings, const SolidWorld& world, const Vector& speed) const {
  constexpr int kStepsWithoutWall = 10;
  constexpr float kRounding = 0.01f, kAhead = 0.25f, kAbove = 0.05f;
  const bool walks = action == Action::Idle || action == Action::Move || action == Action::Skid || action == Action::Crouch || action == Action::CrouchedSkid;
  if (!walks || !m_wall || m_wall->isPushable || m_stepsWithoutWall <= kStepsWithoutWall || (m_wall->kinds & CollisionMesh::Face::kNoWallGrab) != 0 ||
      Length(speed) < settings.knockbackMinSpeed - kRounding)
    return false;
  const Vector away = Direction({m_wall->normal[0], 0, m_wall->normal[2]}, {});
  if (-Dot(Forward(), away) < std::cos(settings.knockbackMaxAngle * kRadians))
    return false;
  // WallInFrontOfPlayer: it is higher than a step.
  const Vector way = m_wall->point - position;
  return world.FindHit(position + Vector{0, kStepHeight + kAbove - kSole, 0}, Direction({way[0], 0, way[2]}, Forward()) * (kRadius + kAhead), 0).has_value();
}

float Vexx::Size() const {
  constexpr float kShrinks = 4, kShrinkTime = 0.4f, kLeast = 0.01f; // from the links of wraithheart.atr
  if (action != Action::Celebrate || m_actionTime <= kShrinks)
    return 1;
  const float part = std::min((m_actionTime - kShrinks) / kShrinkTime, 1.0f);
  return 1 + (kLeast - 1) * part * part;
}

void Vexx::Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown) {
  m_isInGame = false;
  if (CanBeHurt())
    TakeDamage(settings, source, damage, thrown);
}

void Vexx::Kill(const VexxSettings& settings) {
  if (!IsDying() && health > 0 && action != Action::Celebrate && !m_isProtected && !m_isGuarded)
    TakeDamage(settings, position, health, std::nullopt);
}

void Vexx::Lose() {
  if (IsDying() || action == Action::Celebrate)
    return;
  health = 0;
  velocity = {0, std::min(velocity[1], 0.0f), 0};
  Change(onGround ? Action::Die : Action::DieInAir);
}

void Vexx::HoldAfterRound() {
  velocity[0] = velocity[2] = 0;
  if (!onGround && action != Action::Fall && !IsDying() && action != Action::Celebrate)
    Change(Action::Fall);
}

void Vexx::Knock(const VexxSettings& settings, const Vector& source, const std::optional<Vector>& thrown) {
  if (IsDying() || IsSwimming() || health <= 0 || action == Action::Celebrate || IsGettingPower())
    return;
  m_isInGame = true;
  TakeDamage(settings, source, 0, thrown);
  m_unhurtable = 0;
}

// AttemptToHandleJumpButtonPress: he need not wait until he stands again.
bool Vexx::JumpOutOfBlow(const VexxSettings& settings) {
  constexpr float kGameTime = 0.45f;
  const bool lies = action == Action::KnockedBackLand, getsUp = action == Action::GetUp;
  const bool fits = action == Action::KnockedBack || action == Action::LandHard || action == Action::LandSplat || lies || getsUp;
  if (!fits || (m_isInGame && (lies || (getsUp ? m_actionTime >= kGameTime : m_actionTime <= kGameTime))))
    return false;
  StartInAir(Action::CancelJump, settings.cancelJumpSpeed);
  m_sinceJumpPressed = 1000;
  return true;
}

bool Vexx::CanKickOutOfBlow() const {
  constexpr float kShortest = 0.45f;
  return action >= Action::Flinch && action <= Action::GetUp && m_actionTime > kShortest;
}

void Vexx::KickOutOfBlow(const VexxSettings& settings) { StartInAir(Action::FlareKick, settings.kickSpeed); }

void Vexx::TakeDamage(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown, bool flinches) {
  health -= std::ceil(damage);
  if (damage > 0)
    m_taken = Taken{HarmKind::Usual, health};
  // BounceAndDamage still throws Vexx when the Sumo has no touch damage, but skips hit stun and its red flash.
  if (!thrown || damage > 0)
    m_unhurtable = settings.unhurtableTime;
  if (IsSwimming()) { // there he only loses health
    if (health <= 0)
      Change(Action::Drown);
    return;
  }
  m_pushTime = 0;
  if (health <= 0) {
    if (!onGround) // SuggestedDeathMode. He flies on.
      return Change(Action::DieInAir);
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
  // CCreature::BounceThisAndPlayer: only the touch of a creature makes him flinch. What else hurts him takes health and no more.
  if (!flinches)
    return;
  const Vector way = position - source;
  const Vector away = Direction({way[0], 0, way[2]}, Forward() * -1);
  const bool fromBehind = Dot(Forward(), away) > 0;
  yaw = YawOf(fromBehind ? away : away * -1);
  velocity = away * settings.flinchSpeed;
  m_poleDelay = 0.5f; // HandleFlinch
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

void Vexx::HangAt(const Vector& place, Grip grip) {
  if (IsDying())
    return;
  m_wall.reset();
  velocity = {};
  onGround = false;
  const Action held = grip == Grip::PickedUp ? Action::PickedUp : grip == Grip::Punched ? Action::Punched : Action::Dangle;
  if (action != held)
    Change(held);
  m_actionTime = 0;
  position = place;
}

// The part of HandleDamage that depends on the kind
bool Vexx::Harm(const VexxSettings& settings, const Vector& source, float damage, HarmKind kind, const std::function<float()>& chance) {
  if (IsFlying() || IsDying() || action == Action::Celebrate || health <= 0)
    return false;
  // All that hurts him asks first whether a link protects him (CanBeDamaged), also a region into which he falls to his death: the button into
  // the maze of pyramid_below lets him fall through one. Only what crushes him does not ask (HandleBeingCrushed).
  if (m_isGuarded || (m_isProtected && kind != HarmKind::Crushed))
    return false;
  const bool isFall = kind == HarmKind::Fall || kind == HarmKind::OtherFall;
  // Against these, neither the moment after a hit helps, nor the cheat, nor to be made of stone.
  if (isFall || kind == HarmKind::Squashed || kind == HarmKind::Crushed || kind == HarmKind::Quicksand ||
      (kind == HarmKind::Shock && shockAlwaysHurts))
    m_isProtected = false;
  else if (!CanBeHurt())
    return false;
  if (isFall && damage >= health) {
    health = 0;
    m_taken = Taken{kind, 0};
    m_wall.reset();
    onGround = false;
    m_fallHeight = position[1];
    velocity[1] = std::min(velocity[1], 0.0f); // he flies on to the side
    Change(Action::FallToDeath);
    return true;
  }
  const bool burns = kind == HarmKind::Fire || kind == HarmKind::Lava;
  if (kind == HarmKind::Crushed)
    damage = health;
  TakeDamage(settings, source, damage, std::nullopt, false);
  if (m_taken)
    m_taken->kind = kind;
  if (IsDying() && IsSwimming() && kind == HarmKind::Frozen)
    m_isFrozenDeath = true;
  if (IsDying() && !IsSwimming()) { // SetSuggestedDeathMode
    if (kind == HarmKind::Squashed || kind == HarmKind::Crushed)
      Change(Action::DieSquashed);
    else if (kind == HarmKind::Lava)
      Change(Action::DieLava);
    else if (kind == HarmKind::Quicksand)
      Change(Action::DieQuicksand);
  }
  // SetSuggestedDeathMode(130) and ShockedAdvance: who dies of a shock is shocked first, and dies when that is over.
  if (IsDying() && !IsSwimming() && kind == HarmKind::Shock) {
    m_wall.reset();
    velocity = {0, std::min(velocity[1], 0.0f), 0};
    Change(Action::Shocked);
    return true;
  }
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
    constexpr float kBurnSafeTime = 0.5f;
    m_unhurtable = std::min(m_unhurtable, kBurnSafeTime); // OnFireSetup: fire hurts again much sooner than a blow
    m_poleDelay = 0.5f; // OnFireSetup
    Change(Action::Burn);
  }
  return true;
}

// CPerformance::Blend: nothing else moves him, not even his weight.
void Vexx::Perform(const Vector& place, float newYaw, bool walks) {
  const Vector before = position;
  position = place;
  yaw = newYaw;
  velocity = (place - before) * (1 / kStep);
  // Recorded movement bypasses the stick. EndStep samples this speed for the walk and run animations.
  m_wantedSpeed = walks ? HorizontalSpeed() : 0;
  onGround = true;
  m_wall.reset();
  lean = bank = bob = 0;
  if (action != (walks ? Action::Move : Action::Idle))
    Change(walks ? Action::Move : Action::Idle);
  m_actionTime += kStep;
  EndStep(before);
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

// CLinkEventToChangeMode -> CActor::SetMode("idle"): IdleSetup, and IdleAdvance drops into Fall when not on ground.
void Vexx::Idle() {
  if (IsDying() || IsSwimming() || action == Action::Celebrate)
    return;
  m_wall.reset();
  lean = bank = bob = 0;
  if (onGround) {
    velocity = {};
    if (action != Action::Idle)
      Change(Action::Idle);
    return;
  }
  if (IsOnBar() || IsOnWall() || IsHanging() || IsOnPole() || action == Action::WallGrab || action == Action::PullUp ||
      action == Action::FakeRun || IsPosing() || action == Action::Shocked || IsGettingPower())
    velocity = {0, velocity[1], 0};
  if (action != Action::Fall)
    Change(Action::Fall);
}

void Vexx::Fall() {
  if (IsDying() || IsSwimming() || action == Action::Celebrate)
    return;
  m_wall.reset();
  lean = bank = bob = 0;
  onGround = false;
  if (action != Action::Fall)
    Change(Action::Fall);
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
                      : SameName(mode, "gate_blast_start") || SameName(mode, "put_heart_in_gate") ? Action::GateBlast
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
  m_pushSlows = 0;
}

// BouncePlayerBack in PlayerAttack.cpp, with its settings `pbb` and `pbbd`: all blows that have them have the same
void Vexx::BounceBack(const std::optional<Vector>& from) {
  constexpr float kSpeed = 10, kTime = 0.2f;
  const Vector back = Forward() * -1, way = from ? position - *from : back;
  m_push = Direction({way[0], 0, way[2]}, back) * kSpeed;
  m_pushTime = kTime;
  m_pushSlows = kSpeed / kTime;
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
  const float time = ClipEnd(settings, CurrentClip(settings));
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
  case Action::PickedUp:
  case Action::Punched:
    velocity = {};
    if (m_actionTime > 0.1f) // it is gone
      Change(Action::Fall);
    break;
  case Action::Shocked:
  case Action::Struggle:
  case Action::BreakFree:
    velocity = {0, onGround ? 0 : velocity[1] - gravity, 0};
    if (action == Action::Shocked && m_actionTime >= settings.shockedTime && health <= 0)
      Change(onGround ? Action::Die : Action::DieInAir);
    else if ((action == Action::BreakFree && m_actionTime >= time) || (action == Action::Shocked && m_actionTime >= settings.shockedTime))
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  case Action::WallKnockback: { // WallKnockbackAdvance
    const float speed = HorizontalSpeed(), left = std::max(speed - settings.knockbackSpeed / settings.knockbackTime * kStep, 0.0f);
    velocity = Direction({velocity[0], 0, velocity[2]}, {}) * left;
    if (!onGround || left <= 0 || m_actionTime > settings.knockbackTime)
      Change(onGround ? Action::Idle : Action::Fall);
    break;
  }
  case Action::Burn: // OnFireAdvance
    if (constexpr float kFlies = 0.25f; m_actionTime > kFlies && m_isPushed) {
      constexpr float kSpeed = 5, kBlend = 0.15f;
      const Vector wanted = ForwardOf(m_wantedYaw) * (kSpeed * m_wantedSpeed / TopSpeed(settings));
      for (const std::size_t axis : {0, 2})
        velocity[axis] += (wanted[axis] - velocity[axis]) * kBlend;
    }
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
    if (m_actionTime >= (action == Action::OpenDoors || action == Action::GateBlast ? time : kLongest))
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
  case Action::DieInAir: { // DeadFallingAdvance; after two seconds of falling, or when he has landed, the end is as always
    constexpr float kFalls = 3;
    if (onGround)
      slowDown(settings.flinchTime);
    else
      velocity[1] -= gravity;
    EndLife(kFalls);
    break;
  }
  case Action::FallToDeath: { // the camera stays where it is
    constexpr float kFallsFor = 1;
    velocity[1] -= gravity;
    EndLife(kFallsFor);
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
    EndLife(time);
    break;
  }
}

} // namespace vexxed
