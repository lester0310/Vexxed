#include "mixer.hpp"

#include "curve.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

constexpr float kOne = 4294967296.0f; // one sample, in the numbers of Slot::position
constexpr std::uint32_t kSlotBits = 8;
constexpr float kPi = 3.14159265f;

float Valid(float value, float low, float high, float other) { return std::isfinite(value) ? std::clamp(value, low, high) : other; }

// Goes towards `target` in about kShortFade.
float Approach(float now, float target, float part) {
  const float next = now + (target - now) * part;
  return std::abs(target - next) < 0.0001f ? target : next;
}

// Where a sound starts again, and where it ends
struct Range {
  std::size_t start, end;

  explicit Range(const Sound& sound)
      : start(sound.repeats ? sound.repeatStart : 0), end(sound.repeats ? sound.repeatEnd : sound.Length()) {}
  bool IsValid(const Sound& sound) const { return start < end && end <= sound.Length(); }
};

} // namespace

// PlatformSetSampleModulatorValue and StereoVolumes in audio_platform.cpp. For one channel, the original has a table with
// 3 dB less in the middle (sdk_mix.cpp): the same as this quarter of a circle.
Mixer::Gains Mixer::FindGains(float volume, float balance, bool isStereo) {
  volume = Valid(volume, 0, 1, 0);
  balance = Valid(balance, -1, 1, 0);
  if (!isStereo) {
    const float angle = (balance + 1) * kPi / 4;
    return {volume * std::max(std::cos(angle), 0.0f), volume * std::sin(angle)};
  }
  if (balance == 0)
    return {volume * 0.7f, volume * 0.7f};
  const float quiet = volume * (1 - std::abs(balance)), loud = volume * (1 - (1 - std::abs(balance)) * 0.3f);
  return balance > 0 ? Gains{quiet, loud} : Gains{loud, quiet};
}

Mixer::Mixer(std::uint32_t rate) : m_rate(std::max(rate, 1u)), m_queue(m_rate) {
  for (auto& volume : m_volumes)
    volume.store(1, std::memory_order_relaxed);
  for (auto& volume : m_levelVolumes)
    volume.store(1, std::memory_order_relaxed);
  for (auto& pitch : m_categoryPitches)
    pitch.store(0, std::memory_order_relaxed);
  for (auto& balance : m_categoryBalances)
    balance.store(0, std::memory_order_relaxed);
  m_volumesNow.fill(1);
}

float Mixer::SpeedOf(const Sound& sound, float pitch) const {
  constexpr float kMostPitch = 4800; // CSound::Pitch in sounds_tail.cpp
  return static_cast<float>(sound.rate) / static_cast<float>(m_rate) * std::exp2(Valid(pitch, -kMostPitch, kMostPitch, 0) / 1200);
}

const Mixer::Slot* Mixer::Find(Voice voice) const {
  const std::size_t number = voice & ((1u << kSlotBits) - 1);
  if (voice == 0 || number >= kSlots)
    return nullptr;
  const Slot& slot = m_slots[number];
  return slot.uses == voice >> kSlotBits && !slot.isStopping && slot.isPlaying.load(std::memory_order_acquire) ? &slot : nullptr;
}
Mixer::Slot* Mixer::Find(Voice voice) { return const_cast<Slot*>(std::as_const(*this).Find(voice)); }

Mixer::Slot* Mixer::FindFree() {
  const auto found = std::find_if(m_slots.begin(), m_slots.end(),
                                  [](const Slot& slot) { return !slot.isPlaying.load(std::memory_order_acquire); });
  return found == m_slots.end() ? nullptr : &*found;
}

std::size_t Mixer::CountPlaying() const {
  return static_cast<std::size_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const Slot& slot) {
    return slot.isPlaying.load(std::memory_order_acquire) && !slot.isStopping;
  }));
}

// FindOpenChannel in audio_driver.cpp: when all voices are in use, the least important sound stops, but never one that is
// more important than the new one. Of several equal ones, the oldest; the original takes the one with the highest number.
bool Mixer::MakeRoom(int priority) {
  if (CountPlaying() < kVoices)
    return true;
  Slot* least = nullptr;
  for (Slot& slot : m_slots) {
    if (!slot.isPlaying.load(std::memory_order_acquire) || slot.isStopping || slot.priority > priority)
      continue;
    if (!least || slot.priority < least->priority || (slot.priority == least->priority && slot.order < least->order))
      least = &slot;
  }
  if (!least)
    return false;
  least->isStopping = true;
  least->stopFade.store(0, std::memory_order_release);
  return true;
}

Mixer::Voice Mixer::Play(const Start& start) {
  if (!start.sound || start.sound->channels == 0 || start.sound->rate == 0 || !Range(*start.sound).IsValid(*start.sound))
    return 0;
  Slot* const slot = FindFree();
  if (!slot || !MakeRoom(start.priority))
    return 0;
  const Gains gains = FindGains(start.volume, start.balance, start.sound->channels > 1);
  slot->volume.store(Valid(start.volume, 0, 1, 0), std::memory_order_relaxed);
  slot->balance.store(Valid(start.balance, -1, 1, 0), std::memory_order_relaxed);
  slot->left.store(gains.left, std::memory_order_relaxed);
  slot->right.store(gains.right, std::memory_order_relaxed);
  slot->speed.store(SpeedOf(*start.sound, start.pitch), std::memory_order_relaxed);
  slot->stopFade.store(-1, std::memory_order_relaxed);
  slot->isHeld.store(false, std::memory_order_relaxed);
  slot->sound = start.sound;
  slot->category = std::min(static_cast<std::size_t>(start.category), kCategories - 1);
  slot->repeats = start.repeats || start.sound->repeats;
  slot->fadeIn = Valid(start.fadeIn, 0, 3600, 0);
  slot->position = 0;
  slot->hasRepeated = false;
  slot->isNew = true;
  slot->fade = slot->fadeIn > 0 ? 0.0f : 1.0f;
  slot->uses = std::max((slot->uses + 1) & ((1u << (32 - kSlotBits)) - 1), 1u);
  slot->priority = start.priority;
  slot->isStopping = false;
  slot->order = ++m_started;
  slot->isPlaying.store(true, std::memory_order_release); // from here on, it belongs to the audio thread
  return slot->uses << kSlotBits | static_cast<std::uint32_t>(slot - m_slots.data());
}

void Mixer::Stop(Voice voice, float fade) {
  if (Slot* const slot = Find(voice)) {
    slot->isStopping = true;
    slot->stopFade.store(Valid(fade, 0, 3600, 0), std::memory_order_release);
  }
}

bool Mixer::IsPlaying(Voice voice) const { return Find(voice) != nullptr; }

// The game thread put the sound there itself, and nobody changes it, so it may be read here.
void Mixer::SetVolume(Voice voice, float volume, float balance) {
  if (Slot* const slot = Find(voice)) {
    slot->volume.store(Valid(volume, 0, 1, 0), std::memory_order_relaxed);
    slot->balance.store(Valid(balance, -1, 1, 0), std::memory_order_relaxed);
    const Gains gains = FindGains(volume, balance, slot->sound->channels > 1);
    slot->left.store(gains.left, std::memory_order_relaxed);
    slot->right.store(gains.right, std::memory_order_relaxed);
  }
}

void Mixer::Hold(Voice voice, bool isHeld) {
  if (Slot* const slot = Find(voice))
    slot->isHeld.store(isHeld, std::memory_order_relaxed);
}

void Mixer::SetPitch(Voice voice, float pitch) {
  if (Slot* const slot = Find(voice))
    slot->speed.store(SpeedOf(*slot->sound, pitch), std::memory_order_relaxed);
}

void Mixer::SetVolume(SoundInfo::Category category, float volume) {
  m_volumes[std::min(static_cast<std::size_t>(category), kCategories - 1)].store(Valid(volume, 0, 1, 1), std::memory_order_relaxed);
}
float Mixer::CategoryVolume(std::size_t category) const {
  return category < kCategories ? m_volumes[category].load(std::memory_order_relaxed) * m_levelVolumes[category].load(std::memory_order_relaxed) : 0;
}
void Mixer::SetCategoryPitch(std::size_t category, float pitch) {
  constexpr float kMostPitch = 4800;
  if (category < kCategories)
    m_categoryPitches[category].store(Valid(pitch, -kMostPitch, kMostPitch, 0), std::memory_order_relaxed);
}
float Mixer::CategoryPitch(std::size_t category) const {
  return category < kCategories ? m_categoryPitches[category].load(std::memory_order_relaxed) : 0;
}
void Mixer::SetCategoryBalance(std::size_t category, float balance) {
  if (category < kCategories)
    m_categoryBalances[category].store(Valid(balance, -1, 1, 0), std::memory_order_relaxed);
}
float Mixer::CategoryBalance(std::size_t category) const {
  return category < kCategories ? m_categoryBalances[category].load(std::memory_order_relaxed) : 0;
}
void Mixer::SetLevelVolume(std::size_t category, float volume) {
  if (category < kCategories)
    m_levelVolumes[category].store(Valid(volume, 0, 1, 1), std::memory_order_relaxed);
}
void Mixer::SetVolume(float volume) { m_volume.store(Valid(volume, 0, 1, 1), std::memory_order_relaxed); }

void Mixer::FreeEnded() {
  for (Slot& slot : m_slots) {
    if (!slot.isPlaying.load(std::memory_order_acquire))
      slot.sound.reset();
  }
}

// Adds a part of one voice, at most kPart frames.
void Mixer::MixSlot(Slot& slot, float* out, std::size_t frames, float volume) noexcept {
  const Sound& sound = *slot.sound;
  const std::size_t channels = sound.channels;
  const std::int16_t* const samples = sound.samples.data();
  const Range range(sound);
  const std::size_t length = range.end - range.start;
  const float seconds = static_cast<float>(frames) / static_cast<float>(m_rate);

  // The volume at the end of this part
  const float stopFade = slot.stopFade.load(std::memory_order_acquire);
  const bool isHeld = slot.isHeld.load(std::memory_order_relaxed);
  if (isHeld && (slot.isNew || (slot.now.left == 0 && slot.now.right == 0))) { // silent already
    if (stopFade >= 0)
      slot.isPlaying.store(false, std::memory_order_release);
    return;
  }
  if (stopFade >= 0)
    slot.fade = std::max(slot.fade - seconds / std::max(stopFade, kShortFade), 0.0f);
  else if (slot.fade < 1)
    slot.fade = std::min(slot.fade + seconds / slot.fadeIn, 1.0f);
  const float loud = isHeld ? 0 : volume * slot.fade * (1 / 32768.0f); // in one part, so that it does not click
  const float categoryBalance = m_categoryBalances[slot.category].load(std::memory_order_relaxed);
  const Gains base = categoryBalance != 0
                         ? FindGains(slot.volume.load(std::memory_order_relaxed), slot.balance.load(std::memory_order_relaxed) + categoryBalance, channels > 1)
                         : Gains{slot.left.load(std::memory_order_relaxed), slot.right.load(std::memory_order_relaxed)};
  const Gains wanted{base.left * loud, base.right * loud};
  if (slot.isNew) {
    slot.now = slot.fadeIn > 0 ? Gains{0, 0} : wanted; // the beginning of a sound stays as sharp as it is
    slot.isNew = false;
  }
  const Gains step{(wanted.left - slot.now.left) / static_cast<float>(frames), (wanted.right - slot.now.right) / static_cast<float>(frames)};

  // The sound at the output's speed
  const float categoryPitch = m_categoryPitches[slot.category].load(std::memory_order_relaxed);
  const float pitchFactor = categoryPitch != 0 ? std::exp2(categoryPitch / 1200.0f) : 1.0f;
  const auto speed = static_cast<std::uint64_t>(static_cast<double>(slot.speed.load(std::memory_order_relaxed) * pitchFactor) * kOne);
  std::array<float, 2 * kPart> sounds;
  const std::size_t sides = std::min<std::size_t>(channels, 2);
  const std::size_t first = slot.position >> 32, last = (slot.position + speed * (frames - 1)) >> 32;
  const auto fill = [&](auto sampleAt) {
    std::uint64_t position = slot.position;
    for (std::size_t i = 0; i < frames; ++i, position += speed) {
      const auto at = static_cast<std::ptrdiff_t>(position >> 32);
      const float between = static_cast<float>(static_cast<std::uint32_t>(position)) / kOne;
      for (std::size_t side = 0; side < sides; ++side)
        sounds[2 * i + side] = Between(sampleAt(at - 1, side), sampleAt(at, side), sampleAt(at + 1, side), sampleAt(at + 2, side), between);
    }
  };
  if (first >= (slot.hasRepeated ? range.start : 0) + 1 && last + 2 < range.end) {
    fill([&](std::ptrdiff_t at, std::size_t side) { return static_cast<float>(samples[static_cast<std::size_t>(at) * channels + side]); });
  } else {
    // Near the ends: silence, or the other end if the sound repeats
    const auto start = static_cast<std::ptrdiff_t>(range.start), end = static_cast<std::ptrdiff_t>(range.end);
    fill([&](std::ptrdiff_t at, std::size_t side) {
      if (slot.repeats && at >= end)
        at = start + (at - start) % static_cast<std::ptrdiff_t>(length);
      else if (slot.hasRepeated && at < start)
        at += static_cast<std::ptrdiff_t>(length);
      return at < 0 || at >= end ? 0.0f : static_cast<float>(samples[static_cast<std::size_t>(at) * channels + side]);
    });
  }

  const std::size_t right = sides - 1; // one channel is heard on both sides
  for (std::size_t i = 0; i < frames; ++i) {
    const float part = static_cast<float>(i);
    out[2 * i] += sounds[2 * i] * (slot.now.left + step.left * part);
    out[2 * i + 1] += sounds[2 * i + right] * (slot.now.right + step.right * part);
  }
  slot.now = wanted;

  slot.position += speed * frames;
  const std::size_t at = slot.position >> 32;
  bool hasEnded = stopFade >= 0 && slot.fade == 0;
  if (at >= range.end) {
    if (slot.repeats) {
      slot.position -= std::uint64_t{(at - range.start) / length * length} << 32;
      slot.hasRepeated = true;
    } else {
      hasEnded = true;
    }
  }
  if (hasEnded)
    slot.isPlaying.store(false, std::memory_order_release); // back to the game thread
}

// Many loud sounds together would be too much. Then everything gets quieter at once, and slowly louder again. The
// GameCube cuts the peaks off instead, which can be heard. A mix that fits is not changed at all.
void Mixer::Limit(float* out, std::size_t frames) noexcept {
  constexpr float kRecovery = 0.3f; // seconds
  float peak = 0;
  for (std::size_t i = 0; i < 2 * frames; ++i)
    peak = std::max(peak, std::abs(out[i]));
  const float needed = peak > 1 ? 1 / peak : 1.0f;
  const float recovered = std::min(m_limit + static_cast<float>(frames) / (kRecovery * static_cast<float>(m_rate)), 1.0f);
  const float before = m_limit;
  m_limit = std::min(needed, recovered);
  if (before == 1 && m_limit == 1)
    return;
  // Down within 16 frames; the few peaks before that are cut off
  const std::size_t change = m_limit < before ? std::min<std::size_t>(frames, 16) : frames;
  const float step = (m_limit - before) / static_cast<float>(change);
  for (std::size_t i = 0; i < frames; ++i) {
    const float volume = i + 1 < change ? before + step * static_cast<float>(i + 1) : m_limit;
    out[2 * i] = std::clamp(out[2 * i] * volume, -1.0f, 1.0f);
    out[2 * i + 1] = std::clamp(out[2 * i + 1] * volume, -1.0f, 1.0f);
  }
}

void Mixer::Mix(float* out, std::size_t frames) noexcept {
  while (frames > 0) {
    const std::size_t count = std::min(frames, kPart);
    std::fill_n(out, 2 * count, 0.0f);
    const float part = std::min(static_cast<float>(count) / (kShortFade * static_cast<float>(m_rate)), 1.0f);
    const bool isPaused = (m_isPaused.load(std::memory_order_relaxed) || m_isHushed.load(std::memory_order_relaxed));
    m_volumeNow = Approach(m_volumeNow, isPaused ? 0 : m_volume.load(std::memory_order_relaxed), part);
    for (std::size_t i = 0; i < kCategories; ++i)
      m_volumesNow[i] = Approach(m_volumesNow[i], m_volumes[i].load(std::memory_order_relaxed) * m_levelVolumes[i].load(std::memory_order_relaxed), part);
    const bool isStill = isPaused && m_volumeNow == 0;
    for (Slot& slot : m_slots) {
      if (!slot.isPlaying.load(std::memory_order_acquire))
        continue;
      if (!isStill)
        MixSlot(slot, out, count, m_volumeNow * m_volumesNow[slot.category]);
      else if (slot.stopFade.load(std::memory_order_acquire) >= 0)
        slot.isPlaying.store(false, std::memory_order_release); // nobody hears that it stops
    }
    if (!isStill) {
      m_queue.Mix(out, count, m_volumeNow);
      if (m_isMono.load(std::memory_order_relaxed))
        for (std::size_t i = 0; i < count; ++i)
          out[2 * i] = out[2 * i + 1] = (out[2 * i] + out[2 * i + 1]) / 2;
      const float wetPart = std::min(static_cast<float>(count) / (0.015f * static_cast<float>(m_rate)), 1.0f);
      m_underwaterNow = Approach(m_underwaterNow, m_isUnderwater.load(std::memory_order_relaxed) ? 1.0f : 0.0f, wetPart);
      if (m_underwaterNow > 0) {
        constexpr float kCutoffHz = 750.0f;
        const float alpha = 1.0f - std::exp(-2.0f * kPi * kCutoffHz / static_cast<float>(m_rate));
        for (std::size_t i = 0; i < count; ++i) {
          for (std::size_t side = 0; side < 2; ++side) {
            const float dry = out[2 * i + side];
            m_lowPass[side] += (dry - m_lowPass[side]) * alpha;
            out[2 * i + side] = dry + (m_lowPass[side] - dry) * m_underwaterNow;
          }
        }
      } else {
        m_lowPass = {};
      }
      Limit(out, count);
    }
    out += 2 * count;
    frames -= count;
  }
}

} // namespace vexxed
