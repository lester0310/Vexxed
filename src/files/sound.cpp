#include "sound.hpp"

#include "other_consoles.hpp"
#include "part_file.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <utility>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kBlock = 8;         // bytes: one with the scale, and 7 with samples
constexpr std::size_t kBlockSamples = 14;

int Signed(std::uint32_t value) { return static_cast<int>(value); }
std::int16_t Signed16(const std::uint8_t* p) { return static_cast<std::int16_t>(Big16(p)); }

// Which sample a position in half bytes is
std::size_t SampleAt(std::uint32_t position) {
  const std::size_t rest = position % (2 * kBlock);
  return position / (2 * kBlock) * kBlockSamples + (rest > 2 ? rest - 2 : 0);
}

struct Header {
  static constexpr std::size_t kSize = 96;
  std::uint32_t samples, rate;
  bool repeats;
  std::uint32_t repeatStart, repeatEnd;
  std::array<int, 16> coefficients;
  int last, beforeLast;

  explicit Header(const std::uint8_t* p)
      : samples(Big32(p)), rate(Big32(p + 8)), repeats(Big16(p + 12) != 0), repeatStart(Big32(p + 16)), repeatEnd(Big32(p + 20)),
        last(Signed16(p + 64)), beforeLast(Signed16(p + 66)) {
    for (std::size_t i = 0; i < coefficients.size(); ++i)
      coefficients[i] = Signed16(p + 28 + 2 * i);
  }
};

// Each sample is guessed from the two before it. The data has only the difference.
class Decoder {
public:
  explicit Decoder(const Header& header) : m_coefficients(header.coefficients), m_last(header.last), m_beforeLast(header.beforeLast) {}

  // Writes `count` samples, at most 14, each `step` after the one before.
  void Decode(const std::uint8_t* block, std::int16_t* out, std::size_t count, std::size_t step) {
    const int scale = 1 << (block[0] & 15);
    const std::size_t pair = (block[0] >> 4 & 7) * std::size_t{2};
    const int a = m_coefficients[pair], b = m_coefficients[pair + 1];
    for (std::size_t i = 0; i < count; ++i) {
      const int byte = block[1 + i / 2];
      const int bits = i % 2 == 0 ? byte >> 4 : byte & 15;
      const int difference = (bits >= 8 ? bits - 16 : bits) * scale;
      const std::int64_t sum = std::int64_t{difference} * 2048 + 1024 + std::int64_t{a} * m_last + std::int64_t{b} * m_beforeLast;
      const int sample = static_cast<int>(std::clamp<std::int64_t>(sum >> 11, -32768, 32767));
      m_beforeLast = m_last;
      m_last = sample;
      out[i * step] = static_cast<std::int16_t>(sample);
    }
  }

private:
  std::array<int, 16> m_coefficients;
  int m_last, m_beforeLast;
};

std::optional<SoundInfo::Type> TypeOf(std::uint32_t number) {
  using Type = SoundInfo::Type;
  switch (number) {
  case 0: return Type::Sample;
  case 32: return Type::Stream;
  case 128: return Type::List;
  case 129: return Type::Random;
  case 130: return Type::FlatRandom;
  case 131: return Type::Sequence;
  case 135: return Type::Segments;
  case 136: return Type::Microphone;
  case 255: return Type::None;
  default: return std::nullopt;
  }
}

} // namespace

std::optional<SoundInfo> SoundInfo::Parse(const Bytes& file, std::string& error) {
  constexpr std::size_t kHeader = 24, kPlays = 0x48, kCount = 0x4C, kConditions = 0x50, kMembers = 0x60;
  constexpr std::uint32_t kIsPlaced = 32, kPlaysAtStop = 16;
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  if (file.size() < kHeader)
    return fail("the description of the sound is too short");
  const std::uint8_t* const p = file.data();
  const auto type = TypeOf(Big32(p + 4));
  const std::uint32_t category = Big32(p + 16);
  if (!type || category > static_cast<std::uint32_t>(Category::Boundary))
    return fail("the type or category of the sound is unknown");
  SoundInfo info;
  info.dataNumber = Signed(Big32(p));
  info.type = *type;
  info.category = static_cast<Category>(category);
  info.isPlaced = (Big32(p + 20) & kIsPlaced) != 0;
  info.playsAtStop = (Big32(p + 20) & kPlaysAtStop) != 0;
  if (info.type == Type::None || info.type == Type::Microphone)
    return info;
  if (file.size() < kPlays + 4)
    return fail("the description of the sound is too short");
  info.priority = Signed(Big32(p + 0x18));
  bool areNumbers = true;
  const auto read = [&](std::size_t at) {
    const float value = BigFloat(p + at);
    areNumbers = areNumbers && std::isfinite(value);
    return value;
  };
  info.volume = read(0x1C);
  info.volumeVariance = read(0x20);
  info.pitch = read(0x24);
  info.pitchVariance = read(0x28);
  info.pitchStep = read(0x2C);
  info.balance = read(0x30);
  info.balanceVariance = read(0x34);
  info.fadeIn = read(0x40);
  info.fadeOut = read(0x44);
  info.plays = Signed(Big32(p + kPlays));
  if (!areNumbers)
    return fail("the volume or pitch of the sound is not a number");
  if (const std::size_t range = info.type == Type::Sample ? 0x70 : 0x60; info.HasData() && info.isPlaced && file.size() >= range + 16) {
    info.nearest = std::max(read(range), 0.01f);
    info.farthest = std::max(read(range + 4), info.nearest);
    info.rolloff = std::max(read(range + 12), 0.0f);
    if (!areNumbers)
      return fail("the distances of the sound are not numbers");
  }
  // The one sound of the type Segments, a piece of music in parts, has more data that is not understood yet.
  if (info.HasData() || info.type == Type::Segments)
    return info;

  // ItemObject::QueueChildrenForObjectLoad
  if (file.size() < kMembers)
    return fail("the list of sounds is too short");
  const std::size_t count = Big32(p + kCount), conditions = Big32(p + kConditions);
  const bool hasWeights = info.type == Type::Random || info.type == Type::FlatRandom;
  const std::size_t most = file.size() / 4;
  if (count > most || conditions > most)
    return fail("the list of sounds has impossible sizes");
  const std::size_t size = 4 * (1 + conditions + (hasWeights ? 1 : 0));
  if (kMembers + 8 * conditions + count * size > file.size())
    return fail("the list of sounds is too short");
  info.delay = read(0x54);
  info.delayVariance = read(0x58);
  if (!areNumbers)
    return fail("the delay of the list is not a number");
  for (std::size_t i = 0; i < conditions; ++i) {
    info.conditions.push_back(Signed(Big32(p + kMembers + 8 * i)));
    info.conditionValues.push_back(Signed(Big32(p + kMembers + 8 * i + 4)));
  }
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint8_t* const member = p + kMembers + 8 * conditions + i * size;
    auto& added = info.members.emplace_back(Member{Signed(Big32(member)), hasWeights ? Signed(Big32(member + 4)) : 1, {}});
    for (std::size_t c = 0; c < conditions; ++c)
      added.values.push_back(Signed(Big32(member + size - 4 * (conditions - c))));
  }
  return info;
}

std::optional<Sound> Sound::Parse(const Bytes& file, std::string& error) {
  constexpr std::uint32_t kSeveral = 0x41414170; // "AAAp"
  constexpr std::size_t kMostChannels = 16;
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  if (file.size() < Header::kSize)
    return fail("the sound is too short");
  Sound sound;
  std::size_t start = 0, part = 0; // `part`: how many bytes of one channel there are before the next one
  if (Big32(file.data()) == kSeveral) {
    part = Big16(file.data() + 4);
    sound.channels = Big16(file.data() + 6);
    start = 8;
    if (sound.channels == 0 || sound.channels > kMostChannels || part == 0 || part % kBlock != 0)
      return fail("the sound has impossible channels");
  }
  const std::size_t data = start + sound.channels * Header::kSize;
  if (file.size() < data)
    return fail("the sound is too short");
  const Header first(file.data() + start);
  const std::size_t length = first.samples;
  const std::size_t blocks = length / kBlockSamples + (length % kBlockSamples != 0 ? 1 : 0);
  // The last block can be cut off after the last sample.
  const std::size_t lastSamples = length - (blocks == 0 ? 0 : (blocks - 1) * kBlockSamples);
  const std::size_t bytes = blocks == 0 ? 0 : (blocks - 1) * kBlock + 1 + (lastSamples + 1) / 2;
  if (first.rate == 0 || first.rate > 192000)
    return fail("the sound has an impossible speed");
  if (sound.channels == 1)
    part = std::max(bytes, kBlock);
  const std::size_t stride = part * sound.channels;
  const auto placeOf = [&](std::size_t channel, std::size_t byte) { return data + byte / part * stride + channel * part + byte % part; };
  if (bytes != 0 && (bytes > file.size() || placeOf(sound.channels - 1, bytes - 1) >= file.size()))
    return fail("the sound is shorter than it says");

  sound.rate = first.rate;
  sound.samples.resize(length * sound.channels);
  for (std::size_t channel = 0; channel < sound.channels; ++channel) {
    const std::uint8_t* const at = file.data() + start + channel * Header::kSize;
    const Header header(at);
    if (header.samples != first.samples || header.rate != first.rate)
      return fail("the channels of the sound do not fit together");
    if (Big16(at + 14) != 0)
      return fail("the coding of the sound is unknown");
    Decoder decoder(header);
    for (std::size_t i = 0; i < blocks; ++i)
      decoder.Decode(file.data() + placeOf(channel, i * kBlock), &sound.samples[i * kBlockSamples * sound.channels + channel],
                     std::min(length - i * kBlockSamples, kBlockSamples), sound.channels);
  }
  if (first.repeats) {
    sound.repeatStart = SampleAt(first.repeatStart);
    sound.repeatEnd = std::min(SampleAt(first.repeatEnd) + 1, length);
    sound.repeats = sound.repeatStart < sound.repeatEnd;
  }
  return sound;
}

std::optional<Sound> Sound::ParseWave(const Bytes& file, std::string& error) {
  const auto number = [&](std::size_t at, std::size_t size) {
    std::size_t value = 0;
    for (std::size_t i = 0; i < size; ++i)
      value |= static_cast<std::size_t>(file[at + i]) << 8 * i;
    return value;
  };
  const auto is = [&](std::size_t at, std::string_view letters) { return std::equal(letters.begin(), letters.end(), file.begin() + static_cast<std::ptrdiff_t>(at)); };
  Sound out;
  std::size_t bytes = 0; // of a sample
  bool isFloat = false;
  error = "this is no .wav file";
  if (file.size() < 12 || !is(0, "RIFF") || !is(8, "WAVE"))
    return std::nullopt;
  error = "only .wav files with 16, 24 or 32 bits and one or two channels are possible";
  for (std::size_t at = 12; at + 8 <= file.size();) {
    const std::size_t begin = at + 8, size = std::min(number(at + 4, 4), file.size() - begin);
    if (is(at, "fmt ") && size >= 16) {
      out.channels = number(begin + 2, 2);
      out.rate = static_cast<std::uint32_t>(number(begin + 4, 4));
      constexpr std::size_t kPlain = 1, kFloat = 3, kWithMore = 0xFFFE;
      const std::size_t kind = number(begin, 2) == kWithMore && size >= 26 ? number(begin + 24, 2) : number(begin, 2), bits = number(begin + 14, 2);
      isFloat = kind == kFloat;
      bytes = bits / 8;
      if ((kind != kPlain && !isFloat) || (bits != 16 && bits != 24 && bits != 32) || (isFloat && bits != 32) || out.channels < 1 || out.channels > 2 || out.rate < 4000 || out.rate > 192000)
        return std::nullopt;
    } else if (is(at, "data") && out.rate != 0) {
      const auto sample = [&](std::size_t place) {
        if (!isFloat)
          return static_cast<std::int16_t>(number(place + bytes - 2, 2)); // the loudest bits come last
        const float value = std::bit_cast<float>(static_cast<std::uint32_t>(number(place, 4)));
        return static_cast<std::int16_t>(std::lround(std::clamp(std::isfinite(value) ? value : 0.0f, -1.0f, 1.0f) * 32767));
      };
      for (std::size_t i = begin; i + bytes * out.channels <= begin + size; i += bytes * out.channels)
        for (std::size_t channel = 0; channel < out.channels; ++channel)
          out.samples.push_back(sample(i + bytes * channel));
      if (out.samples.empty())
        return std::nullopt;
      out.repeats = true;
      out.repeatEnd = out.Length();
      error.clear();
      return out;
    }
    at = begin + size + size % 2;
  }
  return std::nullopt;
}

Bytes Sound::ToWave() const {
  Bytes file;
  const auto text = [&](std::string_view letters) { file.insert(file.end(), letters.begin(), letters.end()); };
  const auto little = [&](std::size_t value, int size) {
    for (int i = 0; i < size; ++i)
      file.push_back(static_cast<std::uint8_t>(value >> 8 * i));
  };
  const std::size_t size = samples.size() * 2;
  file.reserve(44 + size);
  text("RIFF");
  little(36 + size, 4);
  text("WAVEfmt ");
  little(16, 4);
  little(1, 2); // plain samples
  little(channels, 2);
  little(rate, 4);
  little(rate * channels * 2, 4);
  little(channels * 2, 2);
  little(16, 2);
  text("data");
  little(size, 4);
  for (const std::int16_t sample : samples)
    little(static_cast<std::uint16_t>(sample), 2);
  return file;
}

// Lines like: #define IID_0006104_MenuMusic /* Digital Stream */ 6104
std::map<std::string, int, std::less<>> ParseSoundNames(std::string_view header) {
  constexpr std::string_view kStart = "IID_";
  constexpr std::size_t kDigits = 7;
  std::map<std::string, int, std::less<>> names;
  while (!header.empty()) {
    const std::size_t end = std::min(header.find('\n'), header.size());
    std::string_view line = header.substr(0, end);
    header.remove_prefix(std::min(end + 1, header.size()));
    if (!line.starts_with("#define"))
      continue;
    const std::size_t start = line.find(kStart);
    if (start == std::string_view::npos)
      continue;
    line.remove_prefix(start + kStart.size());
    int number = 0;
    const char* const digits = line.data();
    if (line.size() < kDigits + 2 || line[kDigits] != '_' || std::from_chars(digits, digits + kDigits, number).ptr != digits + kDigits)
      continue;
    line.remove_prefix(kDigits + 1);
    names.emplace(line.substr(0, line.find_first_of(" \t\r")), number);
  }
  return names;
}

std::optional<SoundFiles> SoundFiles::Open(const TreeArchive& main, std::string& error) {
  const TreeArchive::Entry* const entry = main.Find("data\\sound\\sound0.tre");
  const TreeArchive::Entry* const header = main.Find("data\\sound\\sound.h");
  const auto names = header ? main.Read(*header) : std::nullopt;
  if (!entry || !names) {
    error = "the archive with the sounds, or the list of their names, is missing";
    return std::nullopt;
  }
  auto archive = main.OpenInner(*entry, error);
  if (!archive)
    return std::nullopt;
  SoundFiles files(std::move(*archive));
  files.m_names = ParseSoundNames({reinterpret_cast<const char*>(names->data()), names->size()});
  return files;
}

namespace {
std::string FileNameOf(int number, const char* ending) {
  char name[64];
  std::snprintf(name, sizeof(name), "data\\sound\\%07d%s", number, ending);
  return name;
}
} // namespace

bool SoundFiles::Has(int number) const { return m_archive.Find(FileNameOf(number, ".mdf")) != nullptr; }
const char* SoundFiles::DataEnding() const {
  const Console console = m_archive.MadeFor();
  return console == Console::Xbox ? ".wav" : console == Console::PlayStation2 ? ".vag" : ".dsp";
}
bool SoundFiles::HasSound(int number) const { return m_archive.Find(FileNameOf(number, DataEnding())) != nullptr; }

std::optional<Bytes> SoundFiles::Read(int number, const char* ending, std::string& error) const {
  const TreeArchive::Entry* const entry = m_archive.Find(FileNameOf(number, ending));
  auto data = entry ? m_archive.Read(*entry) : std::nullopt;
  if (!data)
    error = "sound " + std::to_string(number) + (entry ? " is damaged" : " does not exist");
  return data;
}

std::optional<SoundInfo> SoundFiles::ReadInfo(int number, std::string& error) const {
  auto data = Read(number, ".mdf", error);
  if (data)
    data = ToGameCube(m_archive.MadeFor(), ".mdf", std::move(*data), error);
  return data ? SoundInfo::Parse(*data, error) : std::nullopt;
}

std::optional<Sound> SoundFiles::ReadSound(int number, std::string& error) const {
  const auto data = Read(number, DataEnding(), error);
  if (!data)
    return std::nullopt;
  switch (m_archive.MadeFor()) {
  case Console::Xbox:
    return Sound::ParseXbox(*data, error);
  case Console::PlayStation2:
    return Sound::ParsePlayStation2(*data, error);
  case Console::GameCube:
    break;
  }
  return Sound::Parse(*data, error);
}

} // namespace vexxed
