#include "sound_queue.hpp"

#include "curve.hpp"

#include <algorithm>
#include <bit>

namespace vexxed {

SoundQueue::SoundQueue(std::uint32_t rate) : m_rate(std::max(rate, 1u)), m_frames(std::bit_ceil(static_cast<std::size_t>(m_rate) + 1)) {}

std::uint64_t SoundQueue::Start(std::uint32_t rate, float volume) {
  Stop();
  m_step = std::max(rate, 1u);
  m_position = 0;
  std::fill(std::begin(m_last), std::end(m_last), Frame{});
  m_volume.store(volume, std::memory_order_relaxed);
  m_paused.store(false, std::memory_order_relaxed);
  return m_written.load(std::memory_order_relaxed);
}

void SoundQueue::Stop() { m_end.store(m_written.load(std::memory_order_relaxed), std::memory_order_release); }

void SoundQueue::Add(const std::vector<std::int16_t>& samples) {
  constexpr float kFull = 32768;
  std::uint64_t at = m_written.load(std::memory_order_relaxed);
  const std::uint64_t full = m_read.load(std::memory_order_acquire) + m_frames.size();
  for (std::size_t i = 0; i + 1 < samples.size(); i += 2) {
    std::copy(m_last + 1, m_last + 4, m_last);
    m_last[3] = {samples[i] / kFull, samples[i + 1] / kFull};
    for (; m_position < m_rate; m_position += m_step) {
      if (at == full)
        continue;
      const auto [a, b, c, d] = m_last;
      const auto t = static_cast<float>(m_position) / static_cast<float>(m_rate);
      m_frames[at++ & (m_frames.size() - 1)] = {Between(a.left, b.left, c.left, d.left, t), Between(a.right, b.right, c.right, d.right, t)};
    }
    m_position -= m_rate;
  }
  m_written.store(at, std::memory_order_release);
}

void SoundQueue::Mix(float* out, std::size_t frames, float volume) noexcept {
  constexpr float kFade = 0.005f; // seconds from silent to loud, so that nothing clicks
  const float most = 1 / (kFade * static_cast<float>(m_rate));
  const std::uint64_t end = m_end.load(std::memory_order_acquire); // before `written`, so that it is not more than that
  const std::uint64_t written = m_written.load(std::memory_order_acquire);
  const bool paused = m_paused.load(std::memory_order_acquire);
  std::uint64_t at = m_read.load(std::memory_order_relaxed);
  for (std::size_t i = 0; i < frames && at != written; ++i) {
    const bool stopping = at < end;
    const float wanted = stopping || paused ? 0 : volume * m_volume.load(std::memory_order_relaxed);
    m_volumeNow += std::clamp(wanted - m_volumeNow, -most, most);
    if (stopping && m_volumeNow == 0) {
      at = end;
      break; // what comes after it can wait for the next part, a moment later
    }
    if (paused && m_volumeNow == 0)
      break;
    const Frame& frame = m_frames[at & (m_frames.size() - 1)];
    out[2 * i] += frame.left * m_volumeNow;
    out[2 * i + 1] += frame.right * m_volumeNow;
    ++at;
  }
  if (at == written)
    m_volumeNow = 0;
  m_read.store(at, std::memory_order_release);
}

} // namespace vexxed
