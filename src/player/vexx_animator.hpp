// Chooses and mixes Vexx's animations, so that he looks like what he does.
#pragma once

#include "files/animation.hpp"
#include "player/vexx.hpp"
#include "player/vexx_settings.hpp"

#include <array>
#include <vector>

namespace vexxed {

class VexxAnimator {
public:
  // One animation for each Clip, all with the same number of bones.
  using Animations = std::array<Animation, kClips>;

  // Returns how his bones are turned and moved, `seconds` after the last time.
  const std::vector<Animation::Key>& Update(const Animations& animations, const VexxSettings& settings, const Vexx& vexx,
                                            float seconds);

private:
  Clip m_clip = Clip::Count;                // none yet
  float m_time = 0;                         // in the animation; for the ones he walks with, from 0 to 1
  std::vector<Animation::Key> m_pose, m_old; // `m_old`: how he was when the animation changed
  float m_blendTime = 0, m_blended = 0;     // how long the change takes, and how much of it is over
};

} // namespace vexxed
