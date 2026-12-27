#include "sound_player.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

constexpr int kMostLevels = 8; // of lists in lists

bool Fits(const SoundInfo::Member& member, const std::vector<int>& values) {
  for (std::size_t i = 0; i < member.values.size() && i < values.size(); ++i) {
    if (member.values[i] != 0 && values[i] != 0 && member.values[i] != values[i])
      return false;
  }
  return true;
}

bool IsList(const SoundInfo& info) {
  using Type = SoundInfo::Type;
  return info.type == Type::List || info.type == Type::Random || info.type == Type::FlatRandom || info.type == Type::Sequence;
}

} // namespace

// GetCollisionMaterialTypeAndModifierSoundIndex in Sounds.cpp
int GroundSound(std::uint32_t materials) { return std::bit_width(materials & 0xFFFF) + 1; }
int GroundModifier(std::uint32_t materials) { return std::bit_width(materials >> 16) + 1; }

// QueueInstance and FillPlayingList in AudioInstance.cpp. If the members had different weights, the original would choose
// one and then not play it. No list of the game has them; here the weights do what they should.
std::vector<std::size_t> SoundChooser::Choose(const SoundInfo& list, const std::vector<int>& values, Random& random) {
  using Type = SoundInfo::Type;
  if (m_used.size() != list.members.size() || m_values != values) { // a new condition starts anew, as in SetVariance
    m_used.assign(list.members.size(), false);
    m_values = values;
  }
  std::vector<std::size_t> fitting;
  for (std::size_t i = 0; i < list.members.size(); ++i) {
    if (Fits(list.members[i], values))
      fitting.push_back(i);
  }
  if (list.type == Type::List || fitting.empty())
    return fitting;
  if (list.type == Type::Sequence) {
    const auto next = std::lower_bound(fitting.begin(), fitting.end(), m_next);
    const std::size_t chosen = next == fitting.end() ? fitting.front() : *next;
    m_next = chosen + 1;
    return {chosen};
  }
  if (list.type == Type::FlatRandom) {
    if (std::all_of(fitting.begin(), fitting.end(), [&](std::size_t i) { return m_used[i]; }))
      m_used.assign(m_used.size(), false);
    std::erase_if(fitting, [&](std::size_t i) { return m_used[i]; });
  }
  const auto weightOf = [&](std::size_t i) { return static_cast<std::uint64_t>(std::max(list.members[i].weight, 0)); };
  std::uint64_t all = 0;
  for (const std::size_t i : fitting)
    all += weightOf(i);
  std::size_t chosen = fitting.front();
  if (all == 0) {
    chosen = fitting[random() % fitting.size()];
  } else {
    std::uint64_t rest = random() % all;
    for (const std::size_t i : fitting) {
      chosen = i;
      if (rest < weightOf(i))
        break;
      rest -= weightOf(i);
    }
  }
  m_used[chosen] = true;
  return {chosen};
}

float SoundPlayer::Place::VolumeOf(const SoundInfo& info) const {
  if (!info.isPlaced || distance <= info.nearest)
    return 1;
  const float volume = 1 / (1 + info.rolloff / info.nearest * (std::min(distance, info.farthest) - info.nearest));
  return volume < 0.00001f ? 0 : volume;
}

SoundPlayer::SoundPlayer(Mixer& mixer, Source source, std::uint32_t seed)
    : m_mixer(mixer), m_source(std::move(source)), m_random(seed) {}

float SoundPlayer::Next(float low, float high) {
  constexpr auto kRange = static_cast<float>(SoundChooser::Random::max() - SoundChooser::Random::min());
  return low + (high - low) * (static_cast<float>(m_random() - SoundChooser::Random::min()) / kRange);
}

const SoundInfo* SoundPlayer::FindInfo(int number) {
  auto found = m_infos.find(number);
  if (found == m_infos.end())
    found = m_infos.emplace(number, m_source.readInfo(number)).first;
  return found->second ? &*found->second : nullptr;
}

std::shared_ptr<const Sound> SoundPlayer::FindSound(int number) {
  constexpr std::size_t kLong = 1000000; // samples: 2 megabytes
  if (const auto found = m_sounds.find(number); found != m_sounds.end())
    return found->second;
  if (const auto found = m_longSounds.find(number); found != m_longSounds.end()) {
    if (auto sound = found->second.lock())
      return sound;
  }
  auto read = m_source.readSound(number);
  auto sound = read ? std::make_shared<const Sound>(std::move(*read)) : nullptr;
  if (sound && sound->samples.size() > kLong)
    m_longSounds[number] = sound;
  else
    m_sounds[number] = sound; // also remembers what is missing
  return sound;
}

SoundInfo::Category SoundPlayer::CategoryOf(int number) {
  const SoundInfo* info = FindInfo(number);
  for (int depth = 0; info && IsList(*info) && !info->members.empty() && depth < kMostLevels; ++depth)
    info = FindInfo(info->members[0].number);
  return info ? info->category : SoundInfo::Category::Other;
}

// The voices are numbered 1 English, 3 French, 4 German, 6 Spanish and 7 Italian. Without a number, all of them would speak at once.
void SoundPlayer::SetLanguage(int language) {
  constexpr int kAmerican = 1, kBritish = 2, kJapanese = 5; // nobody speaks the last two
  SetCondition(SoundCondition::Language, language < 1 || language == kBritish || language == kJapanese ? kAmerican : language);
}

void SoundPlayer::Load(int number) {
  std::vector<int> waiting{number}, done;
  while (!waiting.empty()) {
    const int next = waiting.back();
    waiting.pop_back();
    if (std::find(done.begin(), done.end(), next) != done.end())
      continue;
    done.push_back(next);
    const SoundInfo* const info = FindInfo(next);
    if (info && info->HasData())
      FindSound(info->dataNumber);
    else if (info && IsList(*info)) {
      const auto language = std::find(info->conditions.begin(), info->conditions.end(), static_cast<int>(SoundCondition::Language)) - info->conditions.begin();
      for (const auto& member : info->members) {
        const int spoken = static_cast<std::size_t>(language) < member.values.size() ? member.values[static_cast<std::size_t>(language)] : 0;
        if (spoken == 0 || spoken == m_conditions[static_cast<int>(SoundCondition::Language)])
          waiting.push_back(member.number);
      }
    }
  }
}

// StartPlayback in AudioInstance.cpp. If a sound has a variance, its own value with a random part replaces the one that a
// list or the game gives to it. Then its own value is added once more by SetModulatorValue, so it counts twice. That
// looks like a mistake, but the game sounds like this.
SoundPlayer::Values SoundPlayer::Vary(const SoundInfo& info, Values values) {
  if (info.volumeVariance != 0) {
    values.volume = info.volume;
    if (info.volumeVariance >= 0.02f)
      values.volume = std::min(info.volume + Next(-0.5f, 0.5f) * info.volumeVariance, 1.0f);
  }
  if (info.pitchVariance != 0) {
    values.pitch = info.pitch;
    if (info.pitchVariance >= 2 && info.pitchStep > 1) {
      const int steps = static_cast<int>(std::min(info.pitchVariance / info.pitchStep, 1000.0f)) + 1;
      values.pitch += static_cast<float>(static_cast<int>(m_random() % static_cast<unsigned>(steps)) - steps / 2) * info.pitchStep;
    }
  }
  if (info.balanceVariance != 0)
    values.balance = info.balance + Next(-1, 1) * info.balanceVariance;
  return {std::clamp(values.volume * info.volume, 0.0f, 1.0f), std::clamp(values.balance + info.balance, -1.0f, 1.0f),
          values.pitch + info.pitch};
}

std::vector<int> SoundPlayer::ConditionsOf(const SoundInfo& list, const Options& options) const {
  std::vector<int> values = list.conditionValues;
  values.resize(list.conditions.size());
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (const auto found = m_conditions.find(list.conditions[i]); found != m_conditions.end())
      values[i] = found->second;
    if (list.conditions[i] == static_cast<int>(SoundCondition::GroundModifier) && options.groundModifier != 0)
      values[i] = options.groundModifier;
    for (const auto& [condition, value] : options.conditions)
      if (condition == list.conditions[i])
        values[i] = value;
    if (list.conditions[i] == static_cast<int>(SoundCondition::Ground) && options.ground != 0)
      values[i] = options.ground;
  }
  return values;
}

// Starts one sound, or what a list chooses. `atStop`: only the members that play when their list stops
void SoundPlayer::Add(Entry& entry, int number, const Values& given, int depth, bool atStop) {
  const SoundInfo* const info = FindInfo(number);
  if (!info || depth > kMostLevels)
    return;
  const Values values = Vary(*info, given);
  if (info->HasData()) {
    const auto sound = FindSound(info->dataNumber);
    Voice voice{0, values.volume, values.balance, values.pitch, info};
    voice.voice = m_mixer.Play({sound, info->category, info->priority, VolumeOf(entry, voice), BalanceOf(entry, voice), values.pitch + entry.options.pitch,
                                info->plays == 0, entry.options.fadeIn.value_or(info->fadeIn)});
    if (voice.voice != 0)
      entry.voices.push_back(voice);
    return;
  }
  if (!IsList(*info))
    return;
  const auto playsAtStop = [&](std::size_t member) {
    const SoundInfo* const found = FindInfo(info->members[member].number);
    return found && found->playsAtStop;
  };
  if (atStop) {
    for (std::size_t i = 0; i < info->members.size(); ++i) {
      if (playsAtStop(i))
        Add(entry, info->members[i].number, values, depth + 1, false);
    }
    return;
  }
  for (const std::size_t i : m_choosers[number].Choose(*info, ConditionsOf(*info, entry.options), m_random)) {
    if (!playsAtStop(i))
      Add(entry, info->members[i].number, values, depth + 1, false);
  }
}

void SoundPlayer::Begin(Entry& entry) {
  Add(entry, entry.number, {entry.options.volume, entry.options.balance, 0}, 0, false);
  const SoundInfo* const info = FindInfo(entry.number);
  if (info && entry.repeats)
    entry.wait = std::max(info->delay + Next(-0.5f, 0.5f) * info->delayVariance, 0.0f); // SetNextStart
}

SoundPlayer::Playing SoundPlayer::Play(int number, const Options& options) {
  const SoundInfo* const info = FindInfo(number);
  if (!info)
    return 0;
  Entry entry{number, options, 1, 0, {}, {}, {}, IsList(*info) && info->plays == 0, info->delay > 0, 0, std::max(info->fadeOut, 0.0f)};
  Begin(entry);
  if (entry.voices.empty() && !entry.repeats)
    return 0;
  m_last = std::max(m_last + 1, 1u);
  m_playing[m_last] = std::move(entry);
  return m_last;
}

void SoundPlayer::Stop(Playing playing, std::optional<float> fade) {
  const auto found = m_playing.find(playing);
  if (found == m_playing.end())
    return;
  Entry entry = std::move(found->second);
  m_playing.erase(found);
  for (const Voice& voice : entry.voices)
    m_mixer.Stop(voice.voice, fade.value_or(entry.fadeOut));
  const SoundInfo* const info = FindInfo(entry.number);
  if (info && IsList(*info))
    Add(entry, entry.number, {entry.options.volume, entry.options.balance, 0}, 0, true);
}

void SoundPlayer::SetVolume(Playing playing, float volume, float duration) {
  const auto found = m_playing.find(playing);
  if (found == m_playing.end())
    return;
  volume = std::clamp(volume, 0.0f, 1.0f);
  if (duration > 0) {
    found->second.volumeRamp = {volume, duration};
    return;
  }
  found->second.volumeRamp.remaining = 0;
  found->second.volume = volume;
  SetVolumes(found->second);
}

void SoundPlayer::SetBalance(Playing playing, float balance, float duration) {
  const auto found = m_playing.find(playing);
  if (found == m_playing.end())
    return;
  balance = std::clamp(balance, -1.0f, 1.0f);
  if (duration > 0) {
    found->second.balanceRamp = {balance, duration};
    return;
  }
  found->second.balanceRamp.remaining = 0;
  found->second.balance = balance;
  SetVolumes(found->second);
}

// The third modulator of a sound, which is added to what the sound and its lists say
void SoundPlayer::SetPitch(Playing playing, float pitch) {
  const auto found = m_playing.find(playing);
  if (found == m_playing.end() || found->second.options.pitch == pitch)
    return;
  found->second.options.pitch = pitch;
  for (const Voice& voice : found->second.voices)
    m_mixer.SetPitch(voice.voice, voice.pitch + pitch);
}

void SoundPlayer::Hold(Playing playing, bool isHeld) {
  const auto found = m_playing.find(playing);
  if (found == m_playing.end())
    return;
  found->second.isHeld = isHeld;
  for (const Voice& voice : found->second.voices)
    m_mixer.Hold(voice.voice, isHeld);
}

void SoundPlayer::SetPlace(Playing playing, const Place& place) {
  const auto found = m_playing.find(playing);
  if (found == m_playing.end())
    return;
  found->second.options.place = place;
  SetVolumes(found->second);
}

float SoundPlayer::VolumeOf(const Entry& entry, const Voice& voice) {
  return voice.volume * entry.volume * entry.options.place.VolumeOf(*voice.info);
}

// Cheap3DCalc3DEffects: something at one side is still heard with both ears.
float SoundPlayer::BalanceOf(const Entry& entry, const Voice& voice) {
  const float placed = voice.info->isPlaced ? entry.options.place.side * 0.5f : 0;
  return std::clamp(voice.balance + entry.balance + placed, -1.0f, 1.0f);
}

void SoundPlayer::SetVolumes(const Entry& entry) {
  for (const Voice& voice : entry.voices)
    m_mixer.SetVolume(voice.voice, VolumeOf(entry, voice), BalanceOf(entry, voice));
}

void SoundPlayer::Update(float passed) {
  const auto advanceRamp = [&](float& value, Ramp& ramp) {
    if (ramp.remaining <= 0)
      return false;
    if (passed >= ramp.remaining) {
      value = ramp.target;
      ramp.remaining = 0;
    } else if (passed > 0) {
      value += (ramp.target - value) * (passed / ramp.remaining);
      ramp.remaining -= passed;
    }
    return true;
  };
  for (auto next = m_playing.begin(); next != m_playing.end();) {
    Entry& entry = next->second;
    std::erase_if(entry.voices, [&](const Voice& voice) { return !m_mixer.IsPlaying(voice.voice); });
    if (!entry.isHeld) {
      const bool volChanged = advanceRamp(entry.volume, entry.volumeRamp);
      const bool balChanged = advanceRamp(entry.balance, entry.balanceRamp);
      if (volChanged || balChanged)
        SetVolumes(entry);
    }
    if (entry.repeats && !entry.isHeld) {
      entry.wait -= passed;
      if (entry.wait <= 0 && (entry.hasDelay || entry.voices.empty()))
        Begin(entry);
    }
    next = entry.voices.empty() && !entry.repeats ? m_playing.erase(next) : std::next(next);
  }
  m_mixer.FreeEnded();
}

} // namespace vexxed
