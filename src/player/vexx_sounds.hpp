// The sounds of Vexx: his steps, his voice, jumping, landing and sliding.
#pragma once

#include "audio/sound_player.hpp"
#include "player/play.hpp"
#include "player/vexx_animator.hpp"
#include "player/vexx_settings.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace vexxed {

class VexxSounds {
public:
  // Where the sounds go: to a SoundPlayer, or to a test
  struct Output {
    std::function<SoundPlayer::Playing(int number, const SoundPlayer::Options& options)> play;
    std::function<void(SoundPlayer::Playing playing, float fade)> stop;

    static Output To(SoundPlayer& player);
  };

  // All that he can play, to load them before
  static std::vector<int> Numbers(const VexxSettings& settings);

  // Once a frame, after Play and VexxAnimator
  void Update(const Play& play, const VexxAnimator& animator, const Output& output);

private:
  void Start(const VexxSound& sound, std::uint32_t groundTypes, const Output& output);

  std::map<int, SoundPlayer::Playing> m_slots; // what plays in them
  SoundPlayer::Playing m_sliding = 0;
  bool m_isHeld = false;      // something holds him, and his sounds are deeper
  bool m_wasSlope = false;    // he slides on a slope, not crouched
  bool m_groansNext = true;   // only every second hard landing
};

} // namespace vexxed
