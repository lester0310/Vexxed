// Sends the mixer's signal to the sound card, through SDL.
#pragma once

#include "mixer.hpp"

#include <memory>
#include <string>

struct SDL_AudioStream;

namespace vexxed {

class SoundOutput {
public:
  static constexpr std::uint32_t kRate = 48000; // SDL converts it if the sound card needs another one

  // Starts to play. Returns nothing, and a message in `error`, if there is no sound card: then nobody calls the mixer,
  // and no sound should be started. The mixer must live longer than this.
  static std::unique_ptr<SoundOutput> Open(Mixer& mixer, std::string& error);
  ~SoundOutput();
  SoundOutput(const SoundOutput&) = delete;
  SoundOutput& operator=(const SoundOutput&) = delete;

private:
  SoundOutput() = default;

  SDL_AudioStream* m_stream = nullptr;
};

} // namespace vexxed
