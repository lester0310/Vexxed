#include "level_sounds.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <utility>

namespace vexxed {

using namespace vector_math;

namespace {

// What an event does, its parameter "a"
constexpr float kMostPitch = 4800; // cents
constexpr std::uint32_t kPlay = 1, kStop = 2, kPause = 4, kResume = 8, kForget = 0x10, kVolume = 0x20, kPitch = 0x40, kPan = 0x80, kHushAll = 0x400, kGoOnAll = 0x800, kStopAll = 0x4000;
// Where, its parameter "f"
constexpr std::uint32_t kAtContact = 1, kOnGround = 4, kEndsFar = 8;
constexpr float kNormalDistance = 20;

} // namespace

SoundPlayer::Place Listener::Hear(const Vector& sound) const {
  const Vector way = sound - position;
  const float distance = Length(way);
  return {distance, distance > 0.00001f ? std::clamp(Dot(way, right) / distance, -1.0f, 1.0f) : 0};
}

// Like S=1450,V=0,0,V=1,1: each V gives a condition of a list its value. 0 is any.
std::vector<std::pair<int, int>> ReadConditions(const std::string& text) {
  std::vector<std::pair<int, int>> out;
  for (std::size_t at = text.find("V="); at != std::string::npos; at = text.find("V=", at + 1)) {
    int condition = 0, value = 0;
    const char* const end = text.data() + text.size();
    const auto first = std::from_chars(text.data() + at + 2, end, condition);
    if (first.ec == std::errc() && first.ptr != end && *first.ptr == ',' && std::from_chars(first.ptr + 1, end, value).ec == std::errc() && value != 0)
      out.emplace_back(condition, value);
  }
  return out;
}

// Like S=3044, S=5590,V=2,0 or 0
int LevelSounds::NumberOf(const LinkEvent& event) {
  const std::string& text = event.parameters.Text("soundfile");
  int number = 0;
  if (event.kind != EventKind::PlaySound || !text.starts_with("S=") ||
      std::from_chars(text.data() + 2, text.data() + text.size(), number).ec != std::errc())
    return 0;
  return std::max(number, 0);
}

LevelSounds::Heard* LevelSounds::Find(Owner owner, std::size_t object, int slot, int number) {
  const auto found = std::find_if(m_sounds.begin(), m_sounds.end(), [&](const Heard& heard) {
    return heard.owner == owner && (owner != Owner::Object || heard.object == object) &&
           (slot != 0 ? heard.slot == slot : heard.number == number);
  });
  return found == m_sounds.end() ? nullptr : &*found;
}

void LevelSounds::Stop(Heard& heard, std::optional<float> fade) {
  m_player.Stop(heard.playing, fade);
  heard.playing = 0;
  heard.isWaiting = false;
}

void LevelSounds::Forget(const std::function<bool(const Heard&)>& isMeant, std::optional<float> fade) {
  std::erase_if(m_sounds, [&](Heard& heard) {
    if (!isMeant(heard))
      return false;
    Stop(heard, fade);
    return true;
  });
}

float LevelSounds::Value(std::size_t object, int slot, bool isPitch) {
  const Heard* heard = Find(Owner::Object, object, slot, 0);
  return !heard ? 0 : isPitch ? heard->pitch : heard->volume;
}

void LevelSounds::Set(std::size_t object, int slot, bool isPitch, float value) {
  Heard* heard = Find(Owner::Object, object, slot, 0);
  if (!heard || !std::isfinite(value))
    return;
  if (isPitch) {
    heard->pitch = std::clamp(value, -kMostPitch, kMostPitch);
    m_player.SetPitch(heard->playing, heard->pitch);
  } else {
    heard->volume = std::clamp(value, 0.0f, 1.0f);
    m_player.SetVolume(heard->playing, heard->volume);
  }
}

void LevelSounds::SetVolume(std::size_t object, int slot, float volume, float duration) {
  Heard* heard = Find(Owner::Object, object, slot, 0);
  if (!heard || !std::isfinite(volume))
    return;
  heard->volume = std::clamp(volume, 0.0f, 1.0f);
  m_player.SetVolume(heard->playing, heard->volume, duration);
}

void LevelSounds::SetInitialMusic(int number, SoundPlayer::Playing playing, int followUp) {
  m_musicNumber = playing != 0 ? number : 0;
  m_followUpMusic = playing != 0 && followUp != number ? followUp : 0;
  m_music = playing;
  m_hasOverrideMusic = false;
}

void LevelSounds::SwitchAmbientMusic(int number, float fade) {
  if (m_hasOverrideMusic || number == 0)
    return;
  if (number == m_musicNumber && m_player.IsPlaying(m_music))
    return;
  if (m_music != 0)
    m_player.Stop(m_music, fade);
  m_followUpMusic = 0;
  SoundPlayer::Options options;
  options.fadeIn = fade;
  m_music = m_player.Play(number, options);
  m_musicNumber = m_music != 0 ? number : 0;
}

void LevelSounds::Handle(std::size_t object, const LinkEvent& event) {
  const LinkParameters& values = event.parameters;
  const std::uint32_t does = values.Has("a") ? values.Bits("a") : kPlay;
  const std::uint32_t where = values.Bits("f");
  if ((does & (kHushAll | kGoOnAll)) != 0) // PauseAll and ResumeAll of CSoundManager
    m_player.Hush((does & kHushAll) != 0);
  std::optional<float> fadeOut; // empty: as the sound says
  if (values.Number("fo") > 0)
    fadeOut = static_cast<float>(values.Number("fo"));
  const int number = NumberOf(event);
  const bool isMusic = number != 0 && m_player.CategoryOf(number) == SoundInfo::Category::Music;
  if (!m_playsMusic && isMusic)
    return; // FindLevelMusic already chose the music of the level
  if (isMusic && (does & kPlay) != 0 && (number == m_musicNumber || number == m_followUpMusic) && m_player.IsPlaying(m_music))
    return; // already playing this track or its introduction (avoid double-starting or cutting off the intro)
  const int slot = values.Integer("sc");
  const int whose = values.Integer("lg");
  const Owner owner = whose == 1 ? Owner::Level : whose == 2 ? Owner::Game : Owner::Object;
  if ((does & kStopAll) != 0)
    Forget([](const Heard& heard) { return heard.owner != Owner::Game; }, 0.0f);

  int ground = 0, groundModifier = 0;
  if ((does & kPlay) != 0 && (where & kOnGround) != 0 && m_groundOf) { // CActor::GetInformationAboutSoundToBePlayed
    const auto types = m_groundOf(object);
    if (!types)
      return;
    ground = GroundSound(*types);
    groundModifier = (*types >> 16) != 0 ? GroundModifier(*types) : 0;
  }

  Heard* heard = Find(owner, object, slot, number);
  if ((does & kPlay) != 0 && number != 0) {
    if (isMusic && m_music != 0 && m_player.IsPlaying(m_music)) {
      m_player.Stop(m_music, 0.5f);
      m_music = 0;
      m_musicNumber = 0;
      m_followUpMusic = 0;
    }
    if (heard && heard->number != number) { // LoadSound: another sound in the same place ends the old one at once
      Stop(*heard, 0.0f);
      *heard = {};
    } else if (!heard) {
      heard = &m_sounds.emplace_back();
    }
    heard->owner = owner;
    heard->object = object;
    heard->slot = slot;
    heard->number = number;
    heard->isMusic = isMusic;
    heard->hotPoint = values.Text("hpn");
    heard->ground = ground;
    heard->groundModifier = groundModifier;
    heard->conditions = ReadConditions(values.Text("soundfile"));
    heard->offset = {};
    if ((where & (kAtContact | kOnGround)) == 0)
      heard->offset = {static_cast<float>(values.Number("ox")), static_cast<float>(values.Number("oy")), static_cast<float>(values.Number("oz"))};
    const auto distance = static_cast<float>(values.Number("dv", 30));
    heard->farthest = distance == 0 ? kNormalDistance : std::max(distance, 0.0f);
    heard->endsFar = (where & kEndsFar) != 0;
    heard->hasPlace = false;
  }
  if (!heard && isMusic && (does & kStop) != 0 && m_music != 0 && (number == m_musicNumber || number == m_followUpMusic)) {
    m_player.Stop(m_music, fadeOut); // the port has started this music itself, without an event
    m_music = 0;
    m_musicNumber = 0;
    m_followUpMusic = 0;
  }
  if (!heard)
    return;
  if ((does & kStop) != 0)
    Stop(*heard, fadeOut);
  if ((does & kPause) != 0) {
    m_player.Hold(heard->playing, true);
    heard->isWaiting = false;
  }
  heard->isPaused = (does & kPause) != 0 || (heard->isPaused && (does & (kStop | kResume)) == 0);
  if ((does & kResume) != 0) {
    m_player.Hold(heard->playing, false);
    heard->isWaiting = heard->isWaiting || heard->playing == 0;
  }
  if ((does & kVolume) != 0) {
    const auto volume = static_cast<float>(values.Number("vv"));
    heard->volume = std::clamp(values.Integer("vt") == 1 ? volume : heard->volume + volume, 0.0f, 1.0f);
    m_player.SetVolume(heard->playing, heard->volume);
  }
  if ((does & kPitch) != 0) { // CSounds::Pitch
    const auto pitch = static_cast<float>(values.Number("pip"));
    heard->pitch = std::clamp(values.Integer("pit") == 1 ? pitch : heard->pitch + pitch, -kMostPitch, kMostPitch);
    m_player.SetPitch(heard->playing, heard->pitch);
  }
  if ((does & kPan) != 0) { // CSounds::Pan
    const auto pan = static_cast<float>(values.Number("pap"));
    heard->balance = std::clamp(values.Integer("pat") == 1 ? pan : heard->balance + pan, -1.0f, 1.0f);
    m_player.SetBalance(heard->playing, heard->balance);
  }
  if ((does & kPlay) != 0) {
    heard->isWaiting = !heard->isPaused;
    if (const auto fadeIn = static_cast<float>(values.Number("fi")); fadeIn > 0)
      heard->fadeIn = fadeIn;
  }
  if ((does & kForget) != 0 && (does & kPlay) == 0) {
    Stop(*heard, fadeOut);
    m_sounds.erase(m_sounds.begin() + (heard - m_sounds.data()));
  }
}

void LevelSounds::Update(const Listener& listener, const PlaceOf& placeOf) {
  if (m_music != 0 && !m_player.IsPlaying(m_music)) {
    m_music = 0;
    m_musicNumber = 0;
    if (!m_hasOverrideMusic && m_followUpMusic != 0) {
      const int next = std::exchange(m_followUpMusic, 0);
      m_music = m_player.Play(next);
      m_musicNumber = m_music != 0 ? next : 0;
    } else {
      m_hasOverrideMusic = false;
    }
  }
  for (Heard& heard : m_sounds) {
    if (heard.playing != 0 && !m_player.IsPlaying(heard.playing)) {
      if (heard.isMusic && heard.playing == m_music) {
        m_music = 0;
        m_musicNumber = 0;
        m_hasOverrideMusic = false;
      }
      heard.playing = 0;
      if (heard.slot != 0 && !heard.isWaiting)
        m_ended.push_back({static_cast<int>(heard.owner), heard.object, heard.slot});
    }
    if (heard.playing == 0 && !heard.isWaiting)
      continue;
    if (heard.owner == Owner::Object || !std::exchange(heard.hasPlace, true))
      heard.place = placeOf(heard.object, heard.hotPoint) + heard.offset;
    const SoundPlayer::Place place = listener.Hear(heard.place);
    const bool isNear = heard.farthest <= 0 || place.distance <= heard.farthest; // IsSoundWithinDistance
    if (heard.playing != 0 && !isNear && heard.endsFar && !heard.isPaused) {
      Stop(heard, std::nullopt);
      heard.isWaiting = true;
    } else if (heard.isWaiting && isNear) {
      Stop(heard, 0.0f); // the same sound once more
      SoundPlayer::Options options;
      options.fadeIn = heard.fadeIn;
      options.place = place;
      options.volume = heard.volume;
      options.balance = heard.balance;
      options.pitch = heard.pitch;
      options.ground = heard.ground;
      options.groundModifier = heard.groundModifier;
      options.conditions = heard.conditions;
      heard.playing = m_player.Play(heard.number, options);
      if (heard.isMusic && heard.playing != 0) {
        m_music = heard.playing;
        m_musicNumber = heard.number;
        m_hasOverrideMusic = true;
      }
    } else if (heard.playing != 0) {
      m_player.SetPlace(heard.playing, place);
    }
  }
  std::erase_if(m_sounds, [](const Heard& heard) { return heard.playing == 0 && !heard.isWaiting && !heard.isPaused; });
}

void LevelSounds::EndLevel() {
  constexpr float kFade = 0.3f; // seconds; not from the original
  m_ended.clear();
  m_player.Hush(false);
  if (m_music != 0) {
    m_player.Stop(m_music, kFade);
    m_music = 0;
    m_musicNumber = 0;
    m_followUpMusic = 0;
    m_hasOverrideMusic = false;
  }
  for (std::size_t i = 0; i < Mixer::kCategories; ++i)
    m_player.SetLevelVolume(i, 1);
  Forget([](const Heard& heard) { return heard.owner != Owner::Game; }, kFade);
}

bool LevelSounds::Has(std::size_t object) const {
  return std::any_of(m_sounds.begin(), m_sounds.end(), [&](const Heard& heard) { return heard.object == object; });
}

void LevelSounds::Remove(std::size_t object) {
  Forget([&](const Heard& heard) { return heard.owner == Owner::Object && heard.object == object; }, std::nullopt);
}

} // namespace vexxed
