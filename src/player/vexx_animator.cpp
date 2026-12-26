#include "vexx_animator.hpp"

#include "animation/pose.hpp"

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

bool PlaysOnce(Clip clip) {
  return clip == Clip::LandLight || clip == Clip::LandHard || clip == Clip::LandSplat || clip == Clip::WallJump ||
         clip == Clip::LedgeCatch || clip == Clip::PullUp;
}

bool IsAtLedge(Clip clip) {
  return clip == Clip::LedgeCatch || clip == Clip::LedgeHang || clip == Clip::ShimmyLeft || clip == Clip::ShimmyRight;
}

// The bones of his arms
constexpr Arm kArms[2] = {{29, 31, 34}, {16, 18, 21}};

} // namespace

const std::vector<Animation::Key>& VexxAnimator::Update(const Animations& animations, const VexxSettings& settings,
                                                        const Vexx& vexx, float seconds) {
  const auto get = [&](Clip clip) -> const Animation& { return animations[static_cast<std::size_t>(clip)]; };
  const Clip clip = vexx.CurrentClip(settings);
  if (clip != m_clip) {
    // From UpdateWalkAnimPair: he begins to walk slowly, but continues quickly after a fall.
    const bool fromAir = m_clip == Clip::Fall || m_clip == Clip::Panic;
    const bool isSlow = (clip == Clip::Run && !fromAir) || (clip == Clip::Crouch && m_clip == Clip::CrouchedSkid);
    const bool isAtOnce = m_clip == Clip::Count || (clip == Clip::WallJump && m_clip == Clip::WallGrab);
    m_blendTime = isAtOnce ? 0 : clip == Clip::WallGrab ? 0.0667f : isSlow ? 0.5f : IsAtLedge(clip) && IsAtLedge(m_clip) ? 0.1667f : 0.2f;
    m_blended = 0;
    m_old = m_pose;
    m_clip = clip;
    m_time = 0;
  }
  if (clip == Clip::Run) {
    const Walk walk = ChooseWalk(settings, vexx.averageSpeed);
    const Animation &slow = get(walk.slow), &fast = get(walk.fast);
    const float length = slow.Length() + walk.amount * (fast.Length() - slow.Length());
    // Both animations are at the same part of the step.
    if (length > 0)
      m_time = std::fmod(m_time + seconds * walk.speed / length, 1.0f);
    m_pose = BlendPoses(TakePose(slow, m_time * slow.Length()), TakePose(fast, m_time * fast.Length()), walk.amount);
  } else {
    m_time += seconds * settings.Get(clip).speed;
    const Animation& animation = get(clip);
    // At exactly its length, the animation would start again.
    m_pose = TakePose(animation, PlaysOnce(clip) ? std::min(m_time, animation.Length() * 0.9999f) : m_time);
    // This animation carries him up. Vexx::PullUp does that already.
    if (clip == Clip::PullUp && !m_pose.empty())
      m_pose[0].move[1] = animation.keys[0].move[1];
  }
  constexpr float kReachTime = 0.1f;
  m_hold = vexx.Hands() ? std::min(m_hold + seconds / kReachTime, 1.0f) : 0;
  m_blended += seconds;
  if (m_blended < m_blendTime && !m_old.empty())
    m_pose = BlendPoses(m_old, m_pose, m_blended / m_blendTime);
  return m_pose;
}

// ClimbingArmIKResolve in player_climb_hands.cpp: the hands are in the animations only roughly where the ledge is.
void VexxAnimator::HoldLedge(const Character& character, const Vexx& vexx, const Matrix& place, std::vector<Matrix>& bones) const {
  using namespace vector_math;
  const LedgeHands* const hands = vexx.Hands();
  if (hands == nullptr || bones.size() <= kArms[0].hand)
    return;
  for (const auto side : {LedgeHands::kLeft, LedgeHands::kRight}) {
    const Vector way = hands->Place(side) - Vector{place[0][3], place[1][3], place[2][3]};
    // The other way round: from the level to the model
    Vector target;
    for (std::size_t i = 0; i < 3; ++i)
      target[i] = place[0][i] * way[0] + place[1][i] * way[1] + place[2][i] * way[2];
    Reach(character, bones, kArms[side], target, m_hold);
  }
}

// InitializeAClimbAnimationHandPositionsSlotForIK in player_climb_hands.cpp
void SetLedgeMoves(VexxSettings& settings, const Character& character, const VexxAnimator::Animations& animations) {
  const auto get = [&](Clip clip) -> const Animation& { return animations[static_cast<std::size_t>(clip)]; };
  const Animation& pullUp = get(Clip::PullUp);
  if (pullUp.frames > 1 && pullUp.bones > 0) {
    settings.ledge.pullUp.clear();
    for (std::size_t frame = 0; frame < pullUp.frames; ++frame)
      settings.ledge.pullUp.push_back(pullUp.keys[frame * pullUp.bones].move[1] - pullUp.keys[0].move[1]);
  }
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
}

} // namespace vexxed
