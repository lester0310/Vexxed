// Reader for the game's sounds: data\sound\sound0.tre, an archive with two kinds of files. Each sound has a number.
//
// 0005581.mdf  describes a sound. All numbers are big-endian:
//   s32 number of the sound that has the data, u32 type, u32 format (lowest byte: channels), u32 size of the data,
//   u32 category, u32 flags, s32 priority, float volume, float volume variance, float pitch, float pitch variance,
//   float pitch step, float balance, float balance variance, ... at 0x40 float fade in, float fade out,
//   s32 how often it plays (0: until it is stopped).
//   Sounds with the flag 32 have a place: float nearest, float farthest and float rolloff at 0x70, 0x74 and 0x7C, or in a
//   stream at 0x60, 0x64 and 0x6C.
//   Lists have more: at 0x4C u32 count, u32 conditions, float delay, float delay variance, and from 0x60 on, for each
//   condition, u32 number and
//   s32 value at the start, then for each member s32 number, s32 weight (only in random lists), and s32 value for each
//   condition. A member can play if each of its values is 0 or the wanted one: like the sound of steps on wood.
// 0005581.dsp  has the data. One channel: a header of 96 bytes, then the data. Several channels: 4 bytes, u16 block size,
//   u16 channels, a header for each, then a block of each channel in turn. A header has:
//   u32 samples, u32 half bytes, u32 samples a second, u16 whether it repeats, u16 coding (0: 4 bits for each sample),
//   u32 start and u32 end of the part that repeats, u32 start, s16 coefficients[16], u16 gain, u16 first scale,
//   s16 the two samples before the first one
// The positions count half bytes, of which the first two of every 16 are a scale.
//
// The other consoles have the same descriptions, but little-endian, and another kind of file with the data:
// Xbox         0005581.wav  a WAV file with the coding 0x69: blocks of 36 bytes for each channel, with an s16 sample, u8 step, u8, and
//              64 differences of 4 bits
// PlayStation  0005581.vag  a head of 48 bytes, big-endian: "VAGp", u32, u32, u32 size, u32 samples a second; then blocks of 16 bytes:
//              u8 filter and shift, u8 flags (7: the end), 28 differences of 4 bits. Several channels: as above, but the block size
//              and the number of channels are little-endian
// They do not say what repeats: then it is the whole sound.
//
// data\sound\sound.h, left by the developers, has the names. The rules follow audio_item_object.cpp, audio_driver.cpp and
// audio_platform.cpp of Vexx Decompiled.
#pragma once

#include "tree_archive.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vexxed {

struct SoundInfo {
  enum class Type { Sample, Stream, List, Random, FlatRandom, Sequence, Segments, Microphone, None };
  enum class Category { Other, Music, Speech, Effects, UnderWater, Boundary };
  struct Member {
    int number;
    int weight; // how likely it is, compared with the others
    std::vector<int> values; // for each condition; 0 fits always
  };

  int dataNumber = 0; // whose .dsp file it uses
  Type type = Type::None;
  Category category = Category::Other;
  int priority = 0;
  float volume = 1, volumeVariance = 0; // SoundPlayer tells how the variances are used
  float pitch = 0, pitchVariance = 0, pitchStep = 0; // in cents: 1200 is an octave
  float balance = 0, balanceVariance = 0;            // -1 left, 1 right
  float fadeIn = 0, fadeOut = 0;                     // seconds
  int plays = 1; // 0: it repeats until it is stopped
  bool isPlaced = false; // it comes from a place in the level, and is less loud farther away than `nearest`:
  float nearest = 1, farthest = 1, rolloff = 0; // see SoundPlayer::Place
  bool playsAtStop = false; // as a member of a list: only when the list is stopped
  std::vector<int> conditions; // of a list: their numbers
  std::vector<int> conditionValues; // the value of each at the start
  float delay = 0, delayVariance = 0; // of a list that repeats: seconds from one start to the next one
  std::vector<Member> members;

  bool HasData() const { return type == Type::Sample || type == Type::Stream; }

  // Returns nothing, and a message in `error`, if the data is not valid.
  static std::optional<SoundInfo> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

struct Sound {
  std::size_t channels = 1;
  std::uint32_t rate = 0; // samples a second
  std::vector<std::int16_t> samples; // one of each channel in turn
  bool repeats = false;
  std::size_t repeatStart = 0, repeatEnd = 0; // in samples of one channel; the end is not a part of it

  std::size_t Length() const { return samples.size() / channels; }

  // Decodes the whole sound. Returns nothing, and a message in `error`, if the data is not valid.
  static std::optional<Sound> Parse(const std::vector<std::uint8_t>& file, std::string& error);
  // The same for the files of the other consoles
  static std::optional<Sound> ParseXbox(const std::vector<std::uint8_t>& file, std::string& error);
  static std::optional<Sound> ParsePlayStation2(const std::vector<std::uint8_t>& file, std::string& error);
  // A .wav file with 16, 24 or 32 bits for each sample, of which 16 stay. All of it repeats.
  static std::optional<Sound> ParseWave(const std::vector<std::uint8_t>& file, std::string& error);
  // A file that other programs can play
  std::vector<std::uint8_t> ToWave() const;
};

// Names such as MenuMusic, and the numbers of their sounds
std::map<std::string, int, std::less<>> ParseSoundNames(std::string_view header);

class SoundFiles {
public:
  // `main`: the archive with the game's files
  static std::optional<SoundFiles> Open(const TreeArchive& main, std::string& error);

  const std::map<std::string, int, std::less<>>& Names() const { return m_names; }
  bool Has(int number) const;
  // Three sounds are described, but their data is not on the disc.
  bool HasSound(int number) const;
  std::optional<SoundInfo> ReadInfo(int number, std::string& error) const;
  // `number`: SoundInfo::dataNumber
  std::optional<Sound> ReadSound(int number, std::string& error) const;

private:
  explicit SoundFiles(TreeArchive archive) : m_archive(std::move(archive)) {}
  std::optional<std::vector<std::uint8_t>> Read(int number, const char* ending, std::string& error) const;
  const char* DataEnding() const; // of the files with the data

  TreeArchive m_archive;
  std::map<std::string, int, std::less<>> m_names;
};

} // namespace vexxed
