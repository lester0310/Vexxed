// Chooses and mixes Vexx's animations, so that he looks like what he does.
#pragma once

#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/matrix.hpp"
#include "player/vexx.hpp"
#include "player/vexx_settings.hpp"

#include <array>
#include <string_view>
#include <vector>

namespace vexxed {

class VexxAnimator {
public:
  // One animation for each Clip, all with the same number of bones.
  using Animations = std::array<Animation, kClips>;

  // Returns how his bones are turned and moved, `seconds` after the last time.
  const std::vector<Animation::Key>& Update(const Animations& animations, const VexxSettings& settings, const Vexx& vexx,
                                            float seconds);

  // The sounds of the animations at the moments that the last Update passed
  const std::vector<VexxSound>& Sounds() const { return m_sounds; }

  // The animation that he shows, or the stronger one of two that he walks with, and its time at the last Update before and
  // now. For his face
  struct Shown {
    Clip clip = Clip::Idle;
    float before = 0, now = 0; // in seconds
  };
  const Shown& GetShown() const { return m_shown; }

  // While he holds on to a ledge, a wall or a bar: moves his arms, so that his hands are there. `place`: that of his
  // model in the level
  void HoldLedge(const Character& character, const Vexx& vexx, const Matrix& place, std::vector<Matrix>& bones) const;

private:
  Clip m_clip = Clip::Count;                // none yet
  float m_time = 0;                         // in the animation; for the ones he walks with, from 0 to 1
  std::vector<Animation::Key> m_pose, m_old; // `m_old`: how he was when the animation changed
  void CollectSounds(const std::vector<VexxSound>& sounds, float before, float after, float length, bool isWalk);

  std::vector<VexxSound> m_sounds;
  Shown m_shown;
  std::size_t m_lastFoot = kNoFoot;         // the sound of the last step
  static constexpr std::size_t kNoFoot = ~std::size_t{0};
  std::array<float, 2> m_hold{};            // how much of the way his hands are where they hold on, from 0 to 1
  std::string_view m_mode;                  // of the animation, as the game files name it
  Transition m_transition;                  // from the last animation to this one
  float m_blended = 0;                      // how many seconds of the change are over
};

// Finds out how his animations move him at a ledge and on a wall that he climbs.
void SetLedgeMoves(VexxSettings& settings, const Character& character, const VexxAnimator::Animations& animations);

} // namespace vexxed
