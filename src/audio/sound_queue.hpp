// Sound that is made while it plays, such as that of a movie. The game thread adds a bit more in time, and the audio thread
// takes it. Like the mixer, the audio thread never waits here, and never takes or frees memory.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vexxed {

class SoundQueue {
public:
  // `rate`: samples a second that the mixer makes. There is room for more than one second.
  explicit SoundQueue(std::uint32_t rate);

  // For the game thread.
  // Ends what plays and begins something new. `rate`: of the samples to come. Returns the value of Played() for its start.
  std::uint64_t Start(std::uint32_t rate, float volume);
  // `samples`: left and right in turn. What does not fit is lost.
  void Add(const std::vector<std::int16_t>& samples);
  void Stop(); // it gets silent within a moment
  void SetPaused(bool paused) { m_paused.store(paused, std::memory_order_release); }
  bool IsPaused() const { return m_paused.load(std::memory_order_relaxed); }
  // How many frames the audio thread has taken since the program began, also those that Stop has thrown away
  std::uint64_t Played() const { return m_read.load(std::memory_order_acquire); }
  bool IsEmpty() const { return Played() == m_written.load(std::memory_order_relaxed); }

  // For the audio thread. Adds the sound to `out`, left and right. `volume`: goes to this one from the last one.
  void Mix(float* out, std::size_t frames, float volume) noexcept;

private:
  struct Frame {
    float left, right;
  };

  std::uint32_t m_rate;
  std::vector<Frame> m_frames; // a ring; its size is a power of two
  std::atomic<std::uint64_t> m_read{0}, m_written{0};
  std::atomic<std::uint64_t> m_end{0}; // everything before this is thrown away
  std::atomic<float> m_volume{1};
  std::atomic<bool> m_paused{false};
  // Only for the game thread
  // Of the next frame, between the second and the third of `m_last`, and how far it goes for each frame. A sample of the source
  // is m_rate long: with whole numbers, nothing adds up to a difference.
  std::uint64_t m_position = 0, m_step = 1;
  Frame m_last[4]{};
  // Only for the audio thread
  float m_volumeNow = 0;
};

} // namespace vexxed
