#include "sound_output.hpp"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <array>

namespace vexxed {
namespace {

constexpr int kFrameSize = 2 * sizeof(float);

// SDL calls this from its audio thread. `missing`: bytes
void SDLCALL Fill(void* mixer, SDL_AudioStream* stream, int missing, int) {
  std::array<float, 2 * 512> part;
  while (missing > 0) {
    const int frames = std::min((missing + kFrameSize - 1) / kFrameSize, static_cast<int>(part.size() / 2));
    static_cast<Mixer*>(mixer)->Mix(part.data(), static_cast<std::size_t>(frames));
    if (!SDL_PutAudioStreamData(stream, part.data(), frames * kFrameSize))
      return;
    missing -= frames * kFrameSize;
  }
}

} // namespace

std::unique_ptr<SoundOutput> SoundOutput::Open(Mixer& mixer, std::string& error) {
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    error = SDL_GetError();
    return nullptr;
  }
  std::unique_ptr<SoundOutput> output(new SoundOutput); // from here on, its destructor cleans up
  const SDL_AudioSpec format{SDL_AUDIO_F32, 2, static_cast<int>(mixer.Rate())};
  output->m_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, Fill, &mixer);
  if (!output->m_stream) {
    // On Android the fast way to the sound card fails now and then, for example on a Galaxy S23+. The normal one then still works.
    // Other systems do not know this hint.
    SDL_SetHint(SDL_HINT_ANDROID_LOW_LATENCY_AUDIO, "0");
    output->m_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, Fill, &mixer);
    SDL_ResetHint(SDL_HINT_ANDROID_LOW_LATENCY_AUDIO);
  }
  if (!output->m_stream || !SDL_ResumeAudioStreamDevice(output->m_stream)) {
    error = SDL_GetError();
    return nullptr;
  }
  return output;
}

SoundOutput::~SoundOutput() {
  SDL_DestroyAudioStream(m_stream); // also closes the sound card, so that Fill is not called any more
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

} // namespace vexxed
