// The sounds that links play at objects of the level: birds, waterfalls, doors, bridges.
//
// The rules follow Apply of CLinkEventToPlaySound in link_events_front.cpp and sounds_tail.cpp of Vexx Decompiled.
#pragma once

#include "../files/links.hpp"
#include "../files/vector.hpp"
#include "sound_player.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

// Who hears: the ear is where Vexx is, or the camera without him. `right`: of the camera, with the length 1.
struct Listener {
  Vector position, right;

  SoundPlayer::Place Hear(const Vector& sound) const;
};

class LevelSounds {
public:
  // `playsMusic`: events also start music. Otherwise FindLevelMusic does that.
  explicit LevelSounds(SoundPlayer& player, bool playsMusic = false) : m_player(player), m_playsMusic(playsMusic) {}
  void PlayMusic() { m_playsMusic = true; }
  void SetInitialMusic(int number, SoundPlayer::Playing playing, int followUp = 0);
  void SwitchAmbientMusic(int number, float fade = 0.5f);
  int CurrentMusic() const { return m_musicNumber; }
  void SetCategory(std::size_t category, float volume) { m_player.SetLevelVolume(category, volume); }
  void SetLanguage(int language) { m_player.SetLanguage(language); }

  // What the ground is made of on which an object stands (Hit::types), for the sounds of its steps. Empty: it stands on nothing, and these
  // sounds do not play.
  using GroundOf = std::function<std::optional<std::uint32_t>(std::size_t object)>;
  void SetGround(GroundOf groundOf) { m_groundOf = std::move(groundOf); }

  // The number of the sound that an event plays; 0: none
  static int NumberOf(const LinkEvent& event);

  // An event of the kind PlaySound. `placeOf`: where an object, or one of its hot points, is now
  void Handle(std::size_t object, const LinkEvent& event);
  // CSounds::GetVolume, GetPitch and ChangeVolume, ChangePitch for a sound of an object with a number
  float Value(std::size_t object, int slot, bool isPitch);
  void Set(std::size_t object, int slot, bool isPitch, float value);
  void SetVolume(std::size_t object, int slot, float volume, float duration);
  using PlaceOf = std::function<Vector(std::size_t object, const std::string& hotPoint)>;
  // Once a frame, after all events
  void Update(const Listener& listener, const PlaceOf& placeOf);
  // The object is gone. Sounds that belong to the level go on.
  void Remove(std::size_t object);
  // The level is gone. Only sounds that belong to the game go on.
  void EndLevel();

  // Sounds in a numbered place that came to their end since the last call. The object or the whole level hears of it: the cause Sound
  struct Ended {
    int whose; // 0: an object, 1: the level, 2: the game
    std::size_t object;
    int slot;
  };
  std::vector<Ended> TakeEnded() { return std::exchange(m_ended, {}); }
  std::size_t Count() const { return m_sounds.size(); }
  bool Has(std::size_t object) const; // whether a sound stands at it

private:
  enum class Owner { Object, Level, Game };
  struct Heard { // CSoundListEntry
    Owner owner;
    std::size_t object; // where it is; it belongs to it only if the owner is an object
    int slot;           // 0: known by its number
    int number;
    std::string hotPoint;
    Vector offset;
    float farthest = 0;   // it does not start farther away; 0: it always does
    bool endsFar = false; // and it stops there, and starts again when the ear comes back
    bool isWaiting = false, isPaused = false;
    std::optional<float> fadeIn;
    float pitch = 0;
    float volume = 1;
    float balance = 0;
    int ground = 0;         // from GroundSound
    int groundModifier = 0; // from GroundModifier
    bool isMusic = false;
    std::vector<std::pair<int, int>> conditions; // for its list
    bool hasPlace = false; // that of an owner that is not an object stays the same
    Vector place{};
    SoundPlayer::Playing playing = 0;
  };

  Heard* Find(Owner owner, std::size_t object, int slot, int number);
  void Stop(Heard& heard, std::optional<float> fade); // empty: as the sound says
  void Forget(const std::function<bool(const Heard&)>& isMeant, std::optional<float> fade);

  SoundPlayer& m_player;
  bool m_playsMusic;
  int m_musicNumber = 0;
  int m_followUpMusic = 0;
  SoundPlayer::Playing m_music = 0;
  bool m_hasOverrideMusic = false;
  GroundOf m_groundOf;
  std::vector<Heard> m_sounds;
  std::vector<Ended> m_ended;
};

} // namespace vexxed
