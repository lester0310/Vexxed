// How Vexx climbs walls, and moves along bars above him. Two systems of the original: CWallClimber with the files
// player_climb*.cpp, and CClimberProbe. The numbers without a source beside them are from the functions named there.
#include "vexx.hpp"

#include "player/vexx_body.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;
using namespace vexx_body;
using Action = Vexx::Action;

// Where his body belongs, from the middle of his hands: when he climbs up, and otherwise
constexpr Vector kUpPlace = {0, -0.35f, 0.2f}, kWallPlace = {0, -0.5f, 0.2f};
constexpr float kFirstTime = 0.25f;  // in each mode, before a hand moves
constexpr float kPushed = 0.5f;      // how far the stick must be pushed for most things

// The stick as he sees it: x to the right, y forward. Nothing if it is hardly pushed.
Vector StickOf(const VexxControls& controls, bool isPushed) {
  return isPushed ? Vector{controls.right, controls.forward, 0} : Vector{};
}

ClimbMoves::Arms ArmsAt(const std::vector<ClimbMoves::Arms>& moves, float part) {
  const float at = std::clamp(part, 0.0f, 1.0f) * static_cast<float>(moves.size() - 1);
  const std::size_t first = std::min(static_cast<std::size_t>(at), moves.size() - 2);
  const float amount = at - static_cast<float>(first);
  ClimbMoves::Arms arms;
  for (std::size_t i = 0; i < 2; ++i) {
    arms.hands[i] = moves[first].hands[i] * (1 - amount) + moves[first + 1].hands[i] * amount;
    arms.shoulders[i] = moves[first].shoulders[i] * (1 - amount) + moves[first + 1].shoulders[i] * amount;
  }
  return arms;
}

// Moves `move` by `step` towards the range, if the hand is outside of it.
void Limit(float& move, float place, float low, float high, float step) {
  if (place > high)
    move -= step;
  else if (place < low)
    move += step;
}

} // namespace

std::optional<std::array<Vexx::Hold, 2>> Vexx::Holds() const {
  if (IsHanging())
    return std::array{Hold{m_hands.Place(LedgeHands::kLeft), true}, Hold{m_hands.Place(LedgeHands::kRight), true}};
  if (IsOnBar())
    return std::array{Hold{m_barHands[0], action != Action::BarHangRight && m_movingHand != 0},
                      Hold{m_barHands[1], action != Action::BarHangLeft && m_movingHand != 1}};
  if (IsOnWall() && action != Action::ClimbSlide && action != Action::ClimbLeapStart)
    return std::array{Hold{m_wallHands.Place(WallHands::kLeft), m_movingHand != 0}, Hold{m_wallHands.Place(WallHands::kRight), m_movingHand != 1}};
  return std::nullopt;
}

// The hands of the original remember a place on the object, and not in the level: CWallClimber, CShimmyProbe
std::optional<std::size_t> Vexx::HeldObject() const {
  if (IsHanging() || action == Action::PullUp)
    return m_hands.Object();
  if (IsOnWall() && action != Action::ClimbSlide)
    return m_wallHands.Get(WallHands::kLeft).object;
  return IsOnBar() ? std::optional(m_bar) : std::nullopt;
}

std::optional<float> Vexx::ClimbedWall() const {
  if (m_jumpedOffClimb && (action == Action::WallJump || action == Action::WallJumpFall))
    return YawOf(m_wallNormal * -1);
  return IsClimbing() ? std::optional(yaw) : std::nullopt;
}

void Vexx::CarryHands(const Matrix& change) {
  if (IsHanging() || action == Action::PullUp) {
    const float before = m_hands.Middle()[1];
    m_hands.Carry(change);
    m_hungAt = Transform(change, m_hungAt);
    m_pullUpStart += m_hands.Middle()[1] - before;
  } else if (IsOnWall()) {
    m_wallHands.Carry(change);
  } else if (IsOnBar()) {
    for (auto* places : {&m_barHands, &m_barProbes})
      for (Vector& place : *places)
        place = Transform(change, place);
  }
}

// ----- Grabbing -----

// GrabCliff. It does not matter how fast he is, or where he looks.
bool Vexx::GrabToClimb(const SolidWorld& world, const Hit& hit, float deeper) {
  constexpr float kAside = 0.25f;
  if (m_climbDelay > 0 || CanStandAt(world, position, deeper))
    return false;
  if ((hit.kinds & CollisionMesh::Face::kMonkeyBar) != 0)
    return GrabBar(world);
  WallHands hands;
  if (!hands.Grab(world, hit, kAside))
    return false;
  if (!IsHanging())
    m_belowHands = kCatchPlace;
  if (action != Action::ClimbLeap)
    m_leapSide = 0;
  m_wallHands = hands;
  yaw = hands.Yaw();
  Change(Action::ClimbCatch);
  velocity = {};
  m_fallTime = 0;
  // As far as there is room. After that, he follows his hands like at a ledge.
  const Vector way = hands.Middle() + Turned(m_belowHands, yaw) - position;
  const auto blocked = FindBodyHit(world, position, way);
  position = position + way * (blocked ? blocked->fraction : 1);
  return true;
}

// AttemptCliffGrab: straight ahead, and if nothing is there, from there ahead and up
bool Vexx::GrabAhead(const SolidWorld& world) {
  constexpr float kReach = 0.6f, kThin = 0.1f;
  const Vector head = position + Vector{0, kHead, 0}, ahead = Forward() * kReach;
  auto hit = world.FindHit(head, ahead, kThin);
  if (!hit)
    hit = world.FindHit(head + ahead, ahead + Vector{0, kReach, 0}, kThin);
  if (!hit)
    return false;
  m_climbDelay = 0; // all who call this in the original do that before
  return GrabToClimb(world, *hit);
}

// ----- Climbing -----

// CommonClimbSetup and ClimbSetup: the lower hand goes first.
void Vexx::StartClimbing(Action next) {
  constexpr float kLeftIsHigher = 0.6f, kRightIsHigher = 0.1f; // in the animation
  if (next == action)
    return;
  Change(next);
  velocity = {};
  if (next == Action::ClimbUp)
    m_clipStart = m_wallHands.Place(WallHands::kLeft)[1] > m_wallHands.Place(WallHands::kRight)[1] ? kLeftIsHigher : kRightIsHigher;
}

// SetClimbingMode in player_climb_hands.cpp
void Vexx::ClimbAsStick(const Vector& stick) {
  constexpr float kSlide = 0.8f;
  if (stick[1] > 0 ? std::fabs(stick[0]) < kPushed : stick[1] < -kSlide)
    StartClimbing(stick[1] > 0 ? Action::ClimbUp : Action::ClimbSlide);
  else
    StartClimbing(stick[0] > 0 ? Action::ClimbRight : stick[0] < 0 ? Action::ClimbLeft : Action::ClimbIdle);
}

// Which hand moves, from notes in the animations. `time`: in the animation. When a hand moves for the first time, one of
// these notes has already passed.
WallHands::Side Vexx::ClimbingHand(float time) const {
  constexpr float kUpLeft = 0.2333f, kUpRight = 0.7333f, kSideOther = 0.4667f;
  const bool isLeft = action == Action::ClimbUp ? time >= kUpLeft && time < kUpRight : (time < kSideOther) == (action == Action::ClimbLeft);
  return isLeft ? WallHands::kLeft : WallHands::kRight;
}

// ClimbGetNextHandDelta, LimitArmsForClimbUp and LimitArmsForClimbRight: from where the hand is to where it is in the
// animation, but only in the direction in which he climbs, and not too far from him.
Vector Vexx::ClimbingStep(const Vector& hand, const Vector& wanted, bool isLeft, const Vector& stick) const {
  constexpr float kRaised = 0.22f;     // the animation counts higher than it is: 0.4 below his hands, and not 0.62
  constexpr float kHandHeight = 0.55f; // where his hands belong
  const Vector now = Turned(hand - position, -yaw);
  const float height = now[1] - kHandHeight;
  Vector move{};
  if (action == Action::ClimbUp) {
    constexpr float kInner = 0.04f, kOuter = 0.1f, kStepBack = 0.2f, kAside = 0.003f;
    move[1] = wanted[1] + kRaised - now[1];
    if (move[1] <= 0)
      return {};
    move[0] = std::fabs(stick[0]) * kAside; // to the right also if the stick is to the left; a mistake of the original
    Limit(move[0], now[0], isLeft ? -kOuter : kInner, isLeft ? -kInner : kOuter, kStepBack);
    Limit(move[1], height, -kOuter, kOuter, kStepBack);
  } else {
    constexpr float kInner = 0.02f, kOuter = 0.15f, kStepBack = 0.1f, kUpward = 0.023f;
    constexpr float kFar = 0.4f, kNear = 0.05f, kSmallStep = 0.018f; // up and down
    move[0] = wanted[0] - now[0];
    if (action == Action::ClimbLeft ? move[0] >= 0 : move[0] <= 0)
      return {};
    move[1] = stick[1] * kUpward;
    Limit(move[0], now[0], isLeft ? -kOuter : kInner, isLeft ? -kInner : kOuter, kStepBack);
    Limit(move[1], height, -kFar, kFar, kStepBack);
    Limit(move[1], height, -kNear, kNear, kSmallStep);
  }
  return move;
}

// PositionPlayerBetweenClimbers and OrientPlayerOnCliff
bool Vexx::FollowWall(const SolidWorld& world) {
  constexpr float kBack = 0.4f;
  yaw = m_wallHands.Yaw();
  return FollowHands(world, m_wallHands.Middle(), action == Action::ClimbUp ? kUpPlace : kWallPlace, kBack);
}

// He can stand here: he turns around, away from the wall.
bool Vexx::StepOffWall(const SolidWorld& world) {
  if (!CanStandAt(world, position))
    return false;
  yaw = ModAngle(yaw + kPi);
  Change(Action::Idle);
  velocity = {};
  onGround = true;
  m_isStuck = false;
  m_isSlippery = false;
  m_friction = 1;
  m_ground = {0, 1, 0};
  m_edge = {};
  m_fallTime = 0;
  // While he climbed, only his head could touch something. Now his whole body needs room.
  constexpr float kFromWall = kRadius - kWallPlace[2] + 0.01f;
  const Vector away = Forward() * kFromWall;
  const auto blocked = FindBodyHit(world, position, away);
  position = position + away * (blocked ? blocked->fraction : 1);
  return true;
}

// GrabTest in CommonClimbAdvance: where the wall ends, there may be a ledge.
bool Vexx::GrabLedgeAbove(const SolidWorld& world) {
  LedgeHands hands;
  if (m_grabDelay > 0 || !hands.GrabAbove(world, position, yaw) || !hands.Hold(world))
    return false;
  m_hands = hands;
  Change(Action::LedgeHang);
  velocity = {};
  yaw = hands.Yaw(yaw);
  return true;
}

// ClimbIdleAdvance in player_health_heal.cpp, CommonClimbAdvance in player_respawn_point.cpp
void Vexx::Climb(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kReachTime = 0.3f, kWidest = 1.43f, kLongest = 1;
  const Vector stick = StickOf(controls, m_isPushed);
  if (action == Action::ClimbIdle) {
    if (LeapFromWall(settings, controls))
      return;
    if (m_actionTime >= kFirstTime)
      ClimbAsStick(stick);
    if (action != Action::ClimbSlide)
      FollowWall(world);
    return;
  }
  ClimbAsStick(stick);
  if (action == Action::ClimbSlide)
    return;
  const Vector &left = m_wallHands.Place(WallHands::kLeft), &right = m_wallHands.Place(WallHands::kRight);
  if (action != Action::ClimbIdle && m_actionTime >= kReachTime &&
      (Length(left - right) > kWidest || Length(left - position) > kLongest || Length(right - position) > kLongest))
    return LetGo(4, 0);
  if (LeapFromWall(settings, controls))
    return;
  // The original does not move him in this time, and then all at once.
  if (action == Action::ClimbIdle || m_actionTime < kFirstTime) {
    FollowWall(world);
    return;
  }
  if (GrabBar(world)) {
    yaw = ModAngle(yaw + kPi);
    m_barKeepsYaw = true;
    return;
  }
  MoveClimbingHand(settings, world, stick);
}

void Vexx::MoveClimbingHand(const VexxSettings& settings, const SolidWorld& world, const Vector& stick) {
  constexpr float kArm = 0.7f, kLeast = 0.01f;
  constexpr int kMostTries = 3;
  const Clip clip = CurrentClip(settings);
  const auto& animation = settings.Get(clip);
  const float length = std::max(animation.length, kStep);
  const float time = std::fmod(m_clipStart + m_actionTime * animation.speed, length);
  const auto& moves = clip == Clip::ClimbUp ? settings.climb.up : clip == Clip::ClimbLeft ? settings.climb.left : settings.climb.right;
  const ClimbMoves::Arms arms = ArmsAt(moves, time / length);
  const WallHands::Side side = ClimbingHand(time);
  m_movingHand = side == WallHands::kLeft ? 0 : 1;
  const WallHands::Hand before = m_wallHands.Get(side);
  Vector move = ClimbingStep(before.place, arms.hands[side], side == WallHands::kLeft, stick);
  if (Length(move) > 0) {
    // As far as his arm reaches, or else half of that
    const Vector shoulder = position + Turned(arms.shoulders[side], yaw);
    bool isHolding = false;
    for (int i = 0; i < kMostTries && !isHolding; ++i) {
      isHolding = m_wallHands.Move(world, side, move[0], move[1]) && Length(m_wallHands.Place(side) - shoulder) < kArm;
      if (!isHolding) {
        m_wallHands.Set(side, before);
        move = move * 0.5f;
      }
    }
    if ((!isHolding || Length(move) < kLeast) && GrabLedgeAbove(world))
      return;
    yaw = m_wallHands.Yaw();
    if (StepOffWall(world))
      return;
  }
  if (!FollowWall(world))
    m_wallHands.Set(side, before);
}

// DoClimbingLeap in player_climb_update.cpp. Returns whether he left the wall.
bool Vexx::LeapFromWall(const VexxSettings& settings, const VexxControls& controls) {
  constexpr float kDirection = 0.6f, kStraightUp = 1.7f;
  if (!controls.jump)
    return false;
  const int aside = controls.right <= -kDirection ? -1 : controls.right >= kDirection ? 1 : 0;
  const int upward = controls.forward >= kDirection ? 1 : controls.forward <= -kDirection ? -1 : 0;
  m_sinceJumpPressed = 1000;
  if (aside == 0 && upward == 0) {
    // ClimbLeapAway: he turns around, and jumps straight away from the wall.
    constexpr float kDelay = 0.2f;
    m_wallNormal = Forward() * -1;
    m_wallForward = Forward();
    StartJump(settings, Action::WallJump);
    m_climbDelay = kDelay;
    m_jumpedOffClimb = true;
    m_keptSpeed = carriedSpeed;
    velocity = velocity + m_keptSpeed;
    return true;
  }
  float up = 0;
  if (upward > 0)
    up = settings.climbLeapUpSpeed * (aside == 0 ? kStraightUp : 1);
  else if (upward == 0)
    up = settings.climbLeapSideUpSpeed;
  m_leap = Turned({static_cast<float>(aside) * settings.climbLeapSpeed, up, 0}, yaw);
  m_leapSide = upward > 0 ? 0 : aside;
  Change(Action::ClimbLeapStart);
  return true;
}

// LeapFindAndHugWall: the wall pulls him.
bool Vexx::PullToWall(const SolidWorld& world) {
  constexpr float kReach = 1.6f, kThin = 0.2f, kPull = 2;
  const Vector ahead = Forward() * kReach;
  const auto wall = world.FindHit(position, ahead, kThin);
  if (!wall || !WallHands::IsClimbable(*wall))
    return false;
  velocity = velocity + ahead * (wall->fraction * kPull);
  yaw = std::atan2(wall->surface[0], wall->surface[2]);
  return true;
}

// ClimbDownAdvance in player_suit_revert.cpp
void Vexx::SlideDownWall(const SolidWorld& world, const VexxControls& controls) {
  constexpr float kSpeed = 3.7f;
  velocity = {0, -kSpeed, 0};
  if (StepOffWall(world))
    return;
  if (!m_isPushed || controls.forward > -kPushed) {
    if (!GrabAhead(world))
      Change(Action::Fall);
  } else if (!PullToWall(world)) {
    Change(Action::Fall);
  }
}

// ClimbLeapAnticipateAdvance and ClimbLeapFallAdvance. He catches the wall when
// the button is no longer held, or at the top of the leap.
void Vexx::LeapAlongWall(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kFirstWait = 0.7f, kWait = 0.3f;
  if (action == Action::ClimbLeapStart) {
    if (m_actionTime < ClipEnd(settings, CurrentClip(settings)))
      return;
    Change(Action::ClimbLeap);
    m_attackDelay = 0.1f; // ClimbLeapFallSetup
    // The original does not add this, and he falls behind a net that moves.
    m_keptSpeed = carriedSpeed;
    velocity = m_leap + m_keptSpeed;
    m_leapTime = kFirstWait;
    m_fallTime = 0;
    return;
  }
  ControlInAir(settings);
  velocity[1] -= kGravity * settings.gravity * kStep;
  CountFall();
  // The original only waits for the button, and he falls past the wall if it is held too long.
  const bool isPastTop = m_leap[1] > 0 && velocity[1] <= 0;
  if (!controls.jumpHeld || isPastTop) {
    if (GrabAhead(world))
      return;
    if (m_leapTime <= 0)
      return Change(Action::Fall);
    m_leapTime -= kStep;
  }
  if (PullToWall(world))
    m_leapTime = kWait;
  StepOffWall(world);
}

// ClimbLeapCatchAdvance
void Vexx::CatchWall(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kStickTime = 0.5f;
  const float jumpTime = m_leapSide == 0 ? 0.1667f : 0.2333f; // from a note in the animations
  if (m_actionTime >= ClipEnd(settings, CurrentClip(settings)))
    return StartClimbing(Action::ClimbIdle);
  FollowWall(world);
  const Vector stick = StickOf(controls, m_isPushed);
  if (m_actionTime > kStickTime && std::max(std::fabs(stick[0]), std::fabs(stick[1])) > kPushed)
    return StartClimbing(stick[1] > kPushed    ? Action::ClimbUp
                         : stick[1] < -kPushed ? Action::ClimbSlide
                         : stick[0] < 0        ? Action::ClimbLeft
                                               : Action::ClimbRight);
  if (m_actionTime >= jumpTime)
    LeapFromWall(settings, controls);
}

// ----- Bars -----

namespace {

constexpr float kBarRadius = 0.2f;   // of the balls that feel for the bar
constexpr float kBarAbove = 0.8f;    // how far above him the bar is

std::optional<Hit> FindBar(const SolidWorld& world, const Vector& from, float reach) {
  const auto hit = world.FindHit(from, {0, reach, 0}, kBarRadius);
  return hit && (hit->kinds & CollisionMesh::Face::kMonkeyBar) != 0 ? hit : std::nullopt;
}

} // namespace

// CPlayerClimb::CanIGrabAWall, which is about bars, and MonkeyBarIdleSetup
bool Vexx::GrabBar(const SolidWorld& world) {
  constexpr float kAside = 0.15f;
  if (m_barDelay > 0)
    return false;
  const Vector right = RightOf(yaw) * kAside;
  const auto leftBar = FindBar(world, position - right, kBarAbove), rightBar = FindBar(world, position + right, kBarAbove);
  if (!leftBar || !rightBar)
    return false;
  m_barHands = {leftBar->point, rightBar->point};
  m_barProbes = {position - right, position + right};
  m_bar = leftBar->object;
  m_barTypes = leftBar->types;
  Change(Action::BarHangLeft);
  velocity = {};
  m_fallTime = 0;
  m_barLost = m_barBlocked = 0;
  m_barKeepsYaw = false;
  return true;
}

void Vexx::LetGoOfBar() {
  constexpr float kDelay = 0.5f;
  Change(Action::Fall);
  velocity = {};
  m_barDelay = kDelay;
}

// MonkeyBarIdleAdvance and MonkeyBarForwardAdvance in player_climb.cpp
void Vexx::HangOnBar(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls) {
  constexpr float kBack = 0.02f, kLongest = 1.3f, kWidest = 1.43f, kReachTime = 0.3f;
  constexpr float kMostBlocked = 0.2f, kMostLost = 0.4f;
  const auto& [left, right] = m_barHands;
  if (action == Action::BarMove && m_actionTime >= kReachTime &&
      (Length(left - right) > kWidest || Length(left - position) > kLongest || Length(right - position) > kLongest))
    return LetGo(4, 0);
  // PositionPlayerBetweenClimberProbes: below his hands, or below the one that holds
  const Vector hold = action == Action::BarHangLeft ? left : action == Action::BarHangRight ? right : (left + right) * 0.5f;
  if (MoveTo(world, hold - Vector{0, kBarAbove, 0}, kBack))
    m_barBlocked = 0;
  else if ((m_barBlocked += kStep) > kMostBlocked && action == Action::BarMove)
    return LetGoOfBar();
  if (controls.jump) {
    m_sinceJumpPressed = 1000;
    return LetGoOfBar();
  }
  // CPlayerClimb::SetMonkeyBarClimbingMode, and MonkeyBarForwardSetup
  const bool isPushed = m_isPushed && std::max(std::fabs(controls.right), std::fabs(controls.forward)) > kPushed;
  if (action != Action::BarMove) {
    if (!isPushed)
      return;
    const float start = action == Action::BarHangLeft ? 0.4667f : 1.1667f; // in the animation: the other hand moves
    Change(Action::BarMove);
    m_clipStart = start;
    m_barLost = 0;
    return;
  }
  MoveBarHand(settings, world, isPushed);
  if (action != Action::BarMove)
    return;
  if (m_barLost > kMostLost)
    return LetGoOfBar();
  m_barLost += kStep;
  // TurnPlayerWhileMonkeybarClimbing in player_cliff_reach.cpp: at once if he turns far
  constexpr float kAtOnce = 45 * kRadians;
  if (m_isPushed && !m_barKeepsYaw)
    TurnTo(std::fabs(ModAngle(m_wantedYaw - yaw)) > kAtOnce ? kPi : settings.turnSpeed * kRadians * kStep);
}

// MoveActiveClimberProbe and ConstrainArmReach in player_climb_update.cpp
void Vexx::MoveBarHand(const VexxSettings& settings, const SolidWorld& world, bool isPushed) {
  constexpr float kSpeed = 5, kReach = 2.5f;
  constexpr float kRightStart = 0.2667f, kLeftStart = 0.9333f; // from notes in the animation
  constexpr float kInner = 0.05f, kOuter = 0.15f, kAhead = 0.4f, kStepBack = 0.08f;
  const auto& animation = settings.Get(Clip::BarMove);
  const float time = std::fmod(m_clipStart + m_actionTime * animation.speed, std::max(animation.length, kStep));
  const bool isLeft = time < kRightStart || time >= kLeftStart;
  m_movingHand = isLeft ? 0 : 1;
  // From where it felt for the bar before, and not from where it found it: that is a little aside, and he would drift.
  Vector& probe = m_barProbes[isLeft ? 0 : 1];
  Vector next = Turned(probe - position, -yaw);
  next[1] = 0;
  next[2] -= kSpeed * kStep;
  Vector limited = next;
  Limit(limited[0], next[0], isLeft ? -kOuter : kInner, isLeft ? -kInner : kOuter, kStepBack);
  Limit(limited[2], next[2], -kAhead, kAhead, kStepBack);
  if (const auto bar = FindBar(world, position + Turned(limited, yaw), kReach)) {
    m_barHands[isLeft ? 0 : 1] = bar->point;
    probe = position + Turned(limited, yaw);
    m_bar = bar->object;
    m_barTypes = bar->types;
    m_barLost = 0;
  } else {
    // The bar ends. Ahead there may be a wall that he can climb.
    const auto wall = world.FindHit(position + Turned(limited, yaw), Forward() * kReach, kBarRadius);
    if (wall && WallHands::IsClimbable(*wall) && m_climbDelay <= 0 && GrabAhead(world))
      return;
  }
  if (!isPushed) // the other hand holds him
    Change(isLeft ? Action::BarHangRight : Action::BarHangLeft);
}

} // namespace vexxed
