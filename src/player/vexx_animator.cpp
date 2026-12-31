#include "vexx_animator.hpp"

#include "animation/pose.hpp"
#include "player/vexx_modes.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

struct Walk {
  Clip slow, fast;
  float amount; // of the fast one
  float speed;  // how fast it plays
};

// UpdateWalkAnimPair: half way between two speeds, he moves with one animation only.
Walk ChooseWalk(const VexxSettings& settings, float speed) {
  const float sneakToWalk = 0.7f;
  const float walk = (settings.sneakSpeed + settings.walkSpeed) / 2;
  const float jog = (settings.walkSpeed + settings.jogSpeed) / 2;
  const float run = (settings.jogSpeed + settings.runSpeed) / 2;
  const auto part = [&](float low, float high) { return std::clamp((speed - low) / (high - low), 0.0f, 1.0f); };
  if (speed <= sneakToWalk)
    return {Clip::Sneak, Clip::Sneak, 0, std::min(speed / settings.sneakSpeed + 0.1f, 1.0f)};
  if (speed <= walk)
    return {Clip::Sneak, Clip::Walk, part(sneakToWalk, walk), 1};
  if (speed <= jog)
    return {Clip::Walk, Clip::Jog, part(walk, jog), 1};
  if (speed <= run)
    return {Clip::Jog, Clip::Run, part(jog, run), 1};
  return {Clip::Run, Clip::Run, 0, settings.Get(Clip::Run).speed};
}

// The original has a mode for each of these speeds, the port only one.
std::string_view WalkName(const Walk& walk) {
  switch (walk.amount < 0.5f ? walk.slow : walk.fast) {
  case Clip::Sneak: return "sneak";
  case Clip::Walk: return "walk";
  case Clip::Jog: return "jog";
  default: return "run";
  }
}

bool PlaysOnce(Clip clip) {
  return clip == Clip::LandLight || clip == Clip::LandHard || clip == Clip::LandSplat || clip == Clip::WallJump ||
         clip == Clip::LedgeCatch || clip == Clip::PullUp || clip == Clip::LeapUpStart || clip == Clip::LeapUpCatch ||
         clip == Clip::LeapLeftStart || clip == Clip::LeapLeftCatch || clip == Clip::LeapRightStart || clip == Clip::LeapRightCatch ||
         clip == Clip::PoleOnto || clip == Clip::PoleLand || clip == Clip::LeapToShore || (clip >= Clip::Drown && !(clip >= Clip::WallSneak && clip <= Clip::WallSneakRight) && !(clip >= Clip::LookOver && clip <= Clip::CarryFall) && clip != Clip::DieInAir && clip != Clip::SlideLeanLeft && clip != Clip::SlideLeanRight) ||
         (clip >= Clip::Slash1 && clip <= Clip::DiveLand && clip != Clip::ChargeHold && clip != Clip::Dive);
}

// The bones of his arms
constexpr Arm kArms[2] = {{29, 30, 31, 32, 34, -1}, {16, 17, 18, 19, 21, 1}};

} // namespace

// `before` and `after`: the time in the animation. When it repeats, `after` can be more than its length.
void VexxAnimator::CollectSounds(const std::vector<VexxSound>& sounds, float before, float after, float length, bool isWalk) {
  if (!(length > 0))
    return;
  for (std::size_t i = 0; i < sounds.size(); ++i) {
    const float time = sounds[i].time;
    if (!(std::floor((after - time) / length) > std::floor((before - time) / length)))
      continue;
    // When he changes between walking and running, the moments move a little. The same foot must not be heard twice.
    if (isWalk && sounds.size() > 1 && i == m_lastFoot)
      continue;
    if (isWalk)
      m_lastFoot = i;
    m_sounds.push_back(sounds[i]);
  }
}

const std::vector<Animation::Key>& VexxAnimator::Update(const Animations& animations, const VexxSettings& settings,
                                                        const Vexx& vexx, float seconds) {
  const auto get = [&](Clip clip) -> const Animation& { return animations[static_cast<std::size_t>(clip)]; };
  constexpr float kStart = -0.0001f; // so that the sounds at 0 are after it
  const Clip clip = vexx.CurrentClip(settings);
  const bool isNew = clip != m_clip;
  m_sounds.clear();
  if (isNew) {
    // From UpdateWalkAnimPair: he begins to walk slowly, but continues quickly after a fall.
    const bool fromAir = m_clip == Clip::Fall || m_clip == Clip::Panic;
    const bool isSlow = (clip == Clip::Run && !fromAir) || (clip == Clip::Crouch && m_clip == Clip::CrouchedSkid);
    const std::string_view mode = clip == Clip::Run ? WalkName(ChooseWalk(settings, vexx.averageSpeed)) : ModeName(vexx.action);
    m_transition = m_clip == Clip::Count ? Transition{} : settings.transitions.Between(m_mode, mode);
    if (isSlow && m_transition.curve != Transition::Curve::AtOnce)
      m_transition.seconds = 0.5f;
    m_blended = 0;
    m_old = m_pose;
    m_clip = clip;
    m_time = vexx.ClipStart();
    m_lastFoot = kNoFoot;
  }
  m_mode = ModeName(vexx.action);
  if (clip == Clip::Run) {
    const Walk walk = ChooseWalk(settings, vexx.averageSpeed);
    m_mode = WalkName(walk);
    const Animation &slow = get(walk.slow), &fast = get(walk.fast);
    const float length = slow.Length() + walk.amount * (fast.Length() - slow.Length());
    // Both animations are at the same part of the step.
    if (length > 0) {
      const float before = isNew ? kStart : m_time, after = m_time + seconds * walk.speed / length;
      m_time = std::fmod(after, 1.0f);
      const Clip louder = walk.amount < 0.5f ? walk.slow : walk.fast;
      const float itsLength = get(louder).Length();
      CollectSounds(settings.Get(louder).sounds, before * itsLength, after * itsLength, itsLength, true);
      m_shown = {louder, std::max(before, 0.0f) * itsLength, m_time * itsLength};
    }
    m_pose = BlendPoses(TakePose(slow, m_time * slow.Length()), TakePose(fast, m_time * fast.Length()), walk.amount);
  } else {
    const float before = isNew ? m_time + kStart : m_time;
    // UnderwaterIdleAdvance: slower when he hardly moves
    const float speed = clip == Clip::WaterIdle ? std::min(vector_math::Length(vexx.velocity) / settings.fastWaterSpeed + 0.4f, 1.0f)
                        : clip == Clip::CarryWalk ? std::min(vexx.HorizontalSpeed() / settings.carrySpeed, 1.0f) : 1;
    m_time += seconds * settings.Get(clip).speed * speed;
    const Animation& animation = get(clip);
    // The jumps are a pose of only two pictures, over and over. Their sounds must not repeat 30 times a second. How the
    // original prevents that was not found.
    const bool repeats = !PlaysOnce(clip) && animation.frames > 2;
    CollectSounds(settings.Get(clip).sounds, before, m_time, repeats ? animation.Length() : 1e6f, false);
    // At exactly its length, the animation would start again.
    const auto timeIn = [&](float time) {
      return PlaysOnce(clip) ? std::clamp(time, 0.0f, animation.Length() * 0.9999f) : TimeIn(animation, time);
    };
    m_shown = {clip, timeIn(before), timeIn(m_time)};
    // At a door he steps back a little, so that his claws lie on it and not in it. Nothing carries him in these poses (`mf`).
    const bool movesHimself = clip == Clip::OpenDoors || clip == Clip::SceneCrouch;
    m_pose = movesHimself ? TakePose(animation, m_shown.now, 0) : TakePose(animation, m_shown.now);
    // These animations carry him up or forward. The class Vexx does that already.
    if ((clip == Clip::PullUp || clip == Clip::PoleOnto || clip == Clip::Uppercut) && !m_pose.empty())
      m_pose[0].move[1] = animation.keys[0].move[1];
    if (clip == Clip::PullUp && !m_pose.empty())
      m_pose[0].move[0] = animation.keys[0].move[0], m_pose[0].move[2] = animation.keys[0].move[2];
    if ((clip == Clip::Slash1 || clip == Clip::Slash2 || clip == Clip::Slash3) && !m_pose.empty())
      m_pose[0].move[2] = animation.keys[0].move[2];
    if ((clip == Clip::WallSneakLeft || clip == Clip::WallSneakRight) && !m_pose.empty())
      m_pose[0].move[0] = animation.keys[0].move[0];
    if (clip == Clip::LeapToShore && !m_pose.empty()) {
      m_pose[0].move[1] = animation.keys[0].move[1];
      m_pose[0].move[2] = animation.keys[0].move[2];
    }
  }
  constexpr float kReachTime = 0.1f;
  const auto holds = vexx.Holds();
  for (std::size_t side = 0; side < m_hold.size(); ++side) {
    const float change = seconds / kReachTime;
    m_hold[side] = holds ? std::clamp(m_hold[side] + ((*holds)[side].isHolding ? change : -change), 0.0f, 1.0f) : 0;
  }
  m_blended += seconds;
  if (!m_transition.IsOver(m_blended) && !m_old.empty())
    m_pose = BlendPoses(m_old, m_pose, m_transition.Amount(m_blended));
  return m_pose;
}

// ClimbingArmIKResolve in player_climb_hands.cpp: the hands are in the animations only roughly where the ledge is.
void VexxAnimator::HoldLedge(const Character& character, const Vexx& vexx, const Matrix& place, std::vector<Matrix>& bones) const {
  using namespace vector_math;
  const auto hands = vexx.Holds();
  if (!hands || bones.size() <= kArms[0].hand)
    return;
  for (const auto side : {LedgeHands::kLeft, LedgeHands::kRight}) {
    const Vector way = (*hands)[side].place - Vector{place[0][3], place[1][3], place[2][3]};
    // The other way round: from the level to the model
    Vector target;
    for (std::size_t i = 0; i < 3; ++i)
      target[i] = place[0][i] * way[0] + place[1][i] * way[1] + place[2][i] * way[2];
    HoldOn(character, bones, kArms[side], target, {0, 0, 1}, m_hold[side]);
  }
}

// InitializeAClimbAnimationHandPositionsSlotForIK in player_climb_hands.cpp. The original takes the shoulders from the
// skeleton as it is drawn; here they come from the same moment of the animation.
void SetLedgeMoves(VexxSettings& settings, const Character& character, const VexxAnimator::Animations& animations) {
  const auto get = [&](Clip clip) -> const Animation& { return animations[static_cast<std::size_t>(clip)]; };
  const auto readWay = [&](Clip clip, std::vector<float>& way, std::size_t axis = 1, float sign = 1) {
    const Animation& animation = get(clip);
    if (animation.frames < 2 || animation.bones == 0)
      return;
    way.clear();
    for (std::size_t frame = 0; frame < animation.frames; ++frame)
      way.push_back((animation.keys[frame * animation.bones].move[axis] - animation.keys[0].move[axis]) * sign);
  };
  readWay(Clip::PullUp, settings.ledge.pullUp);
  readWay(Clip::PullUp, settings.ledge.pullUpRight, 0);
  readWay(Clip::PullUp, settings.ledge.pullUpForward, 2, -1);
  readWay(Clip::WallSneakLeft, settings.ledge.sneakLeft, 0);
  readWay(Clip::WallSneakRight, settings.ledge.sneakRight, 0);
  readWay(Clip::PoleOnto, settings.climb.poleOnto);
  readWay(Clip::Uppercut, settings.attack.uppercut);
  readWay(Clip::Slash1, settings.attack.slash1, 2, -1); // he looks towards smaller z
  readWay(Clip::Slash2, settings.attack.slash2, 2, -1);
  readWay(Clip::Slash3, settings.attack.slash3, 2, -1);
  readWay(Clip::LeapToShore, settings.swim.leapUp);
  readWay(Clip::LeapToShore, settings.swim.leapForward, 2, -1);
  for (const Clip clip : {Clip::ShimmyLeft, Clip::ShimmyRight}) {
    const Animation& animation = get(clip);
    if (animation.frames < 2 || character.bones.size() != animation.bones || animation.bones <= kArms[0].hand)
      continue;
    auto& hands = clip == Clip::ShimmyLeft ? settings.ledge.left : settings.ledge.right;
    hands.clear();
    for (std::size_t frame = 0; frame < animation.frames; ++frame) {
      const auto first = animation.keys.begin() + static_cast<std::ptrdiff_t>(frame * animation.bones);
      const auto bones = PoseBones(character, std::vector<Animation::Key>(first, first + static_cast<std::ptrdiff_t>(animation.bones)));
      hands.push_back({JointOf(character, bones, kArms[0].hand)[0], JointOf(character, bones, kArms[1].hand)[0]});
    }
  }
  const struct {
    Clip clip;
    std::vector<ClimbMoves::Arms>& moves;
  } kClimbs[] = {{Clip::ClimbUp, settings.climb.up}, {Clip::ClimbLeft, settings.climb.left}, {Clip::ClimbRight, settings.climb.right}};
  for (const auto& [clip, moves] : kClimbs) {
    const Animation& animation = get(clip);
    if (animation.frames < 2 || character.bones.size() != animation.bones || animation.bones <= kArms[0].hand)
      continue;
    moves.clear();
    for (std::size_t frame = 0; frame < animation.frames; ++frame) {
      const auto first = animation.keys.begin() + static_cast<std::ptrdiff_t>(frame * animation.bones);
      const auto bones = PoseBones(character, std::vector<Animation::Key>(first, first + static_cast<std::ptrdiff_t>(animation.bones)));
      ClimbMoves::Arms arms;
      for (std::size_t side = 0; side < 2; ++side) {
        arms.hands[side] = JointOf(character, bones, kArms[side].hand);
        arms.shoulders[side] = JointOf(character, bones, kArms[side].shoulder);
        arms.hands[side][1] -= Vexx::kSole; // the model stands on height 0
        arms.shoulders[side][1] -= Vexx::kSole;
      }
      moves.push_back(arms);
    }
  }
}

} // namespace vexxed
