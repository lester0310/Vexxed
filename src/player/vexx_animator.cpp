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
  return clip == Clip::LandLight || clip == Clip::LandHard || clip == Clip::LandSplat || clip == Clip::WallJump;
}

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
    m_blendTime = isAtOnce ? 0 : clip == Clip::WallGrab ? 0.0667f : isSlow ? 0.5f : 0.2f;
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
    m_time += seconds;
    const Animation& animation = get(clip);
    // At exactly its length, the animation would start again.
    m_pose = TakePose(animation, PlaysOnce(clip) ? std::min(m_time, animation.Length() * 0.9999f) : m_time);
  }
  m_blended += seconds;
  if (m_blended < m_blendTime && !m_old.empty())
    m_pose = BlendPoses(m_old, m_pose, m_blended / m_blendTime);
  return m_pose;
}

} // namespace vexxed
