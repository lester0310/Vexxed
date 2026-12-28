// Mixes many sounds into one stereo signal. It only calculates and does not know the sound card, so it can be tested.
//
// Two threads use it. The game thread starts, changes and stops the voices. The audio thread calls only Mix, which never
// waits, and never takes or frees memory: a voice belongs to the game thread while it is free and to the audio thread
// while it plays, and everything that changes in between is atomic.
//
// The rules for the volumes, the balance and full voices follow audio_platform.cpp and audio_driver.cpp of Vexx Decompiled.
#pragma once

#include "../files/sound.hpp"
#include "sound_queue.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace vexxed {

class Mixer {
public:
  // What the GameCube can play at the same time
  static constexpr std::size_t kVoices = 48;
  static constexpr std::size_t kCategories = 6; // of SoundInfo::Category
  static constexpr float kShortFade = 0.005f;   // seconds: without it, a sound that stops at once would click

  struct Start {
    std::shared_ptr<const Sound> sound;
    SoundInfo::Category category = SoundInfo::Category::Other;
    int priority = 0;       // the higher one wins when all voices are in use
    float volume = 1;       // 0 to 1
    float balance = 0;      // -1 left, 1 right
    float pitch = 0;        // in cents: 1200 is an octave
    bool repeats = false;   // until it is stopped
    float fadeIn = 0;       // seconds
  };
  using Voice = std::uint32_t; // 0: none

  struct Gains {
    float left, right;
  };
  // How loud a sound is on both sides. One with two channels keeps them apart.
  static Gains FindGains(float volume, float balance, bool isStereo);

  explicit Mixer(std::uint32_t rate); // samples a second that Mix makes

  std::uint32_t Rate() const { return m_rate; }

  // For the game thread. A voice that has ended is ignored.
  Voice Play(const Start& start); // returns 0 if all voices are used by more important sounds
  void Stop(Voice voice, float fade = 0);
  bool IsPlaying(Voice voice) const; // not any more once it was stopped, even while it fades out
  void SetVolume(Voice voice, float volume, float balance);
  void SetPitch(Voice voice, float pitch);
  void Hold(Voice voice, bool isHeld); // it is silent, and goes on from the same place later
  void SetVolume(SoundInfo::Category category, float volume);
  float CategoryVolume(std::size_t category) const;
  void SetCategoryPitch(std::size_t category, float pitch);     // cents, added to voices in this category
  float CategoryPitch(std::size_t category) const;
  void SetCategoryBalance(std::size_t category, float balance); // -1 left, 1 right, added to voices in this category
  float CategoryBalance(std::size_t category) const;
  void SetLevelVolume(std::size_t category, float volume); // the same, but from the links of a level, on top of that of the player
  void SetVolume(float volume); // of everything
  void Hush(bool isHushed) { m_isHushed.store(isHushed, std::memory_order_relaxed); } // the same, but for the links of a level
  void SetPaused(bool isPaused) { m_isPaused.store(isPaused, std::memory_order_relaxed); }
  void SetMono(bool isMono) { m_isMono.store(isMono, std::memory_order_relaxed); } // the same sound left and right
  void SetUnderwater(bool isUnderwater) { m_isUnderwater.store(isUnderwater, std::memory_order_relaxed); } // muffles high frequencies
  std::size_t CountPlaying() const;
  void FreeEnded(); // forgets the sounds of voices that have ended
  // For sound that is made while it plays, such as that of a movie. There is only one.
  SoundQueue& Queue() { return m_queue; }
  const SoundQueue& Queue() const { return m_queue; }

  // For the audio thread. Writes `frames` pairs of left and right, all between -1 and 1.
  void Mix(float* out, std::size_t frames) noexcept;

private:
  // As many can fade out while others take their places.
  static constexpr std::size_t kSlots = 2 * kVoices;
  static constexpr std::size_t kPart = 64; // so many frames are mixed at once; volumes change in a line inside a part

  struct Slot {
    std::atomic<bool> isPlaying{false}; // true: the audio thread owns what is not atomic, except for the last group
    std::atomic<float> left{0}, right{0};
    std::atomic<float> volume{1}, balance{0};
    std::atomic<float> speed{1};
    std::atomic<bool> isHeld{false};
    std::atomic<float> stopFade{-1}; // seconds; less than 0: it goes on

    std::shared_ptr<const Sound> sound;
    std::size_t category = 0;
    bool repeats = false;
    float fadeIn = 0;
    std::uint64_t position = 0; // in the sound: the lower 32 bits are the part between two samples
    bool hasRepeated = false;
    bool isNew = true;
    float fade = 1;
    Gains now{0, 0};

    // Only for the game thread
    std::uint32_t uses = 0;
    int priority = 0;
    bool isStopping = false;
    std::uint64_t order = 0;
  };

  Slot* Find(Voice voice);
  const Slot* Find(Voice voice) const;
  Slot* FindFree();
  bool MakeRoom(int priority);
  float SpeedOf(const Sound& sound, float pitch) const;
  void MixSlot(Slot& slot, float* out, std::size_t frames, float volume) noexcept;
  void Limit(float* out, std::size_t frames) noexcept;

  std::uint32_t m_rate;
  SoundQueue m_queue;
  std::array<Slot, kSlots> m_slots;
  std::array<std::atomic<float>, kCategories> m_volumes, m_levelVolumes, m_categoryPitches, m_categoryBalances;
  std::atomic<float> m_volume{1};
  std::atomic<bool> m_isHushed{false}, m_isPaused{false}, m_isMono{false}, m_isUnderwater{false};
  std::uint64_t m_started = 0; // by the game thread
  // Only for the audio thread
  std::array<float, kCategories> m_volumesNow;
  float m_volumeNow = 1;
  float m_underwaterNow = 0;
  std::array<float, 2> m_lowPass{};
  float m_limit = 1;
};

} // namespace vexxed
