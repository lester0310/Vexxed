// Plays the game's sounds by number: chooses from their lists, and gives the voices of the mixer their volume and pitch.
//
// A list plays all of its members (List), one at random (Random), one at random that was not used since all others were
// (FlatRandom), or the next one in turn (Sequence). Only those that fit are used: the ground, for example, chooses the
// sound of a step. Members can be lists themselves.
//
// The rules follow AudioInstance.cpp and sounds_tail.cpp of Vexx Decompiled. Everything here belongs to the game thread.
#pragma once

#include "../files/sound.hpp"
#include "mixer.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

// The conditions that the game's lists have
enum class SoundCondition { Ground = 0, GroundModifier = 1, Language = 2, MusicPart = 3 };

// What a list needs to know about the ground: 2 dirt, 3 grass, 4 metal, 5 sand, 6 snow, 7 soft, 8 squish, 9 stone,
// 10 water, 11 wood, 12 ice, and 1 if the ground has no kind. `materials`: the lower 16 bits of a triangle's material.
int GroundSound(std::uint32_t materials);
// The second sound index from GetCollisionMaterialTypeAndModifierSoundIndex: the upper 16 bits of a triangle's material.
int GroundModifier(std::uint32_t materials);

// Chooses the members of a list, and remembers which were used.
class SoundChooser {
public:
  using Random = std::minstd_rand;

  // Returns the places of the members in the list. `values`: for each condition of the list; 0 fits to everything.
  std::vector<std::size_t> Choose(const SoundInfo& list, const std::vector<int>& values, Random& random);

private:
  std::vector<bool> m_used;
  std::vector<int> m_values;
  std::size_t m_next = 0;
};

class SoundPlayer {
public:
  // Where the sounds come from. Both return nothing if there is no such sound.
  struct Source {
    std::function<std::optional<SoundInfo>(int number)> readInfo;
    std::function<std::optional<Sound>(int number)> readSound; // SoundInfo::dataNumber
  };
  // Where a sound is for the one who hears it. Only sounds with SoundInfo::isPlaced care.
  struct Place {
    float distance = 0;
    float side = 0; // of the direction to it: -1 left, 1 right

    // Attenuation in audio_platform.cpp
    float VolumeOf(const SoundInfo& info) const;
  };
  struct Options {
    float volume = 1;  // 0 to 1
    float balance = 0; // -1 left, 1 right
    float pitch = 0;   // in cents
    int ground = 0;         // from GroundSound; 0: what the list says
    int groundModifier = 0; // from GroundModifier; 0: what the list says
    std::vector<std::pair<int, int>> conditions = {}; // a number of SoundCondition, or another one, and its value
    std::optional<float> fadeIn; // seconds; empty: what the sound says
    Place place = {};
  };
  using Playing = std::uint32_t; // 0: none

  SoundPlayer(Mixer& mixer, Source source, std::uint32_t seed = 1);

  // Reads a sound, or all that a list can play, so that the first use does not wait for the disc.
  // Speech only in the language of the moment. Not for music: long sounds are only kept while they play.
  void Load(int number);
  // Of a list: that of its first sound
  SoundInfo::Category CategoryOf(int number);
  Playing Play(int number, const Options& options);
  Playing Play(int number) { return Play(number, Options()); }
  void Stop(Playing playing) { Stop(playing, std::nullopt); }        // fades out as the sound says
  void Stop(Playing playing, std::optional<float> fade);             // in so many seconds
  bool IsPlaying(Playing playing) const { return m_playing.contains(playing); }
  // Changes all that belongs to it, compared with the volume it started with. If `duration > 0`, ramps over that many seconds.
  void SetVolume(Playing playing, float volume, float duration = 0);
  // Shifts the balance (-1 left, 1 right) of all voices belonging to it. If `duration > 0`, ramps over that many seconds.
  void SetBalance(Playing playing, float balance, float duration = 0);
  void SetPitch(Playing playing, float pitch); // in cents
  void SetPlace(Playing playing, const Place& place);
  void Hold(Playing playing, bool isHeld); // PausePlayback and ResumePlayback
  // The language of what is said from now on: see LevelLinks::Language. At first it is English.
  void SetLevelVolume(std::size_t category, float volume) { m_mixer.SetLevelVolume(category, volume); }
  float CategoryVolume(std::size_t category) const { return m_mixer.CategoryVolume(category); }
  void SetCategoryPitch(std::size_t category, float pitch) { m_mixer.SetCategoryPitch(category, pitch); }
  float CategoryPitch(std::size_t category) const { return m_mixer.CategoryPitch(category); }
  void SetCategoryBalance(std::size_t category, float balance) { m_mixer.SetCategoryBalance(category, balance); }
  float CategoryBalance(std::size_t category) const { return m_mixer.CategoryBalance(category); }
  void Hush(bool isHushed) { m_mixer.Hush(isHushed); } // all sounds stand still
  void SetLanguage(int language);
  void SetCondition(SoundCondition condition, int value) { m_conditions[static_cast<int>(condition)] = value; }

  // Once a frame. `passed`: seconds since the last one
  void Update(float passed);

private:
  struct Values { // that a list gives to its members
    float volume, balance, pitch;
  };
  struct Voice {
    Mixer::Voice voice;
    float volume, balance, pitch;
    const SoundInfo* info;
  };
  struct Ramp {
    float target = 0;
    float remaining = 0; // seconds; <= 0: inactive
  };
  struct Entry {
    int number;
    Options options;
    float volume = 1;  // from SetVolume
    float balance = 0; // from SetBalance
    Ramp volumeRamp{};
    Ramp balanceRamp{};
    std::vector<Voice> voices;
    bool repeats = false;    // a list that chooses again
    bool hasDelay = false;   // a new start waits for the time and not for the last one's end
    float wait = 0;          // seconds until the next start
    float fadeOut = 0;
    bool isHeld = false;
  };

  static float VolumeOf(const Entry& entry, const Voice& voice);
  static float BalanceOf(const Entry& entry, const Voice& voice);
  void SetVolumes(const Entry& entry);
  const SoundInfo* FindInfo(int number);
  std::shared_ptr<const Sound> FindSound(int number);
  Values Vary(const SoundInfo& info, Values values);
  std::vector<int> ConditionsOf(const SoundInfo& list, const Options& options) const;
  void Begin(Entry& entry);
  void Add(Entry& entry, int number, const Values& values, int depth, bool atStop);
  float Next(float low, float high);

  Mixer& m_mixer;
  Source m_source;
  SoundChooser::Random m_random;
  std::map<int, std::optional<SoundInfo>> m_infos;
  std::map<int, std::shared_ptr<const Sound>> m_sounds;
  std::map<int, std::weak_ptr<const Sound>> m_longSounds; // music takes much memory, and is kept only while it plays
  std::map<int, SoundChooser> m_choosers;
  std::map<int, int> m_conditions{{static_cast<int>(SoundCondition::Language), 1}};
  std::map<Playing, Entry> m_playing;
  Playing m_last = 0;
};

} // namespace vexxed
