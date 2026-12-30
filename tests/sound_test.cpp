// Tests of the sound reader with sounds made here, so that no game file is needed.
#include "files/sound.hpp"

#include <cstdio>

using vexxed::Sound;
using vexxed::SoundInfo;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Put(Bytes& bytes, std::size_t at, std::uint32_t value, int size) {
  for (int i = 0; i < size; ++i)
    bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * (size - 1 - i)));
}

static void PutHeader(Bytes& file, std::size_t at, std::uint32_t samples) {
  Put(file, at, samples, 4);
  Put(file, at + 8, 32000, 4);
}

static void TestDecoding() {
  // 16 samples: a block of 14, and 2 more
  Bytes file(96 + 8 + 2, 0);
  PutHeader(file, 0, 16);
  file[96] = 0x04; // differences times 16, nothing guessed
  file[97] = 0x1F; // 1 and -1
  file[98] = 0x78; // 7 and -8
  file[104] = 0x10; // the second pair of coefficients: the sample before, once
  Put(file, 28 + 4, 2048, 2);
  file[105] = 0x30; // 3 more, then the same again
  std::string error;
  auto sound = Sound::Parse(file, error);
  CHECK(sound && sound->channels == 1 && sound->rate == 32000 && sound->Length() == 16 && !sound->repeats);
  CHECK(sound && sound->samples[0] == 16 && sound->samples[1] == -16 && sound->samples[2] == 112 && sound->samples[3] == -128);
  CHECK(sound && sound->samples[13] == 0 && sound->samples[14] == 3 && sound->samples[15] == 3);

  // The part that repeats: from the third sample of the first block to the first one of the second
  Put(file, 12, 1, 2);
  Put(file, 16, 4, 4);
  Put(file, 20, 18, 4);
  sound = Sound::Parse(file, error);
  CHECK(sound && sound->repeats && sound->repeatStart == 2 && sound->repeatEnd == 15);

  // The samples do not leave their limits.
  file[96] = 0x0C;
  file[97] = 0x78;
  sound = Sound::Parse(file, error);
  CHECK(sound && sound->samples[0] == 28672 && sound->samples[1] == -32768);

  const Bytes wave = sound ? sound->ToWave() : Bytes{};
  CHECK(wave.size() == 44 + 32 && wave[0] == 'R' && wave[24] == 0x00 && wave[25] == 0x7D && wave[44] == 0x00 && wave[45] == 0x70);

  const auto back = Sound::ParseWave(wave, error);
  CHECK(back && sound && back->samples == sound->samples && back->rate == sound->rate && back->channels == sound->channels && back->repeats);
  for (std::size_t size = 0; size < 46; ++size)
    CHECK(!Sound::ParseWave(Bytes(wave.begin(), wave.begin() + static_cast<std::ptrdiff_t>(size)), error) && !error.empty());

  // Damaged files
  for (std::size_t size = 0; size < file.size(); ++size)
    CHECK(!Sound::Parse(Bytes(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(size)), error));
  Bytes bad = file;
  Put(bad, 0, 0xFFFFFFFF, 4);
  CHECK(!Sound::Parse(bad, error));
  bad = file;
  Put(bad, 8, 0, 4);
  CHECK(!Sound::Parse(bad, error));
  bad = file;
  Put(bad, 14, 10, 2);
  CHECK(!Sound::Parse(bad, error));
}

static void TestStereo() {
  // Blocks of 8 bytes in turn, two for each channel
  Bytes file(8 + 2 * 96 + 4 * 8, 0);
  Put(file, 0, 0x41414170, 4);
  Put(file, 4, 8, 2);
  Put(file, 6, 2, 2);
  PutHeader(file, 8, 28);
  PutHeader(file, 8 + 96, 28);
  const std::size_t data = 8 + 2 * 96;
  for (std::size_t i = 0; i < 4; ++i)
    file[data + 8 * i + 1] = static_cast<std::uint8_t>((i + 1) << 4);
  std::string error;
  const auto sound = Sound::Parse(file, error);
  CHECK(sound && sound->channels == 2 && sound->Length() == 28);
  CHECK(sound && sound->samples[0] == 1 && sound->samples[1] == 2 && sound->samples[28] == 3 && sound->samples[29] == 4);
  Bytes bad = file;
  Put(bad, 8 + 96, 27, 4);
  CHECK(!Sound::Parse(bad, error));
  bad = file;
  Put(bad, 4, 0, 2);
  CHECK(!Sound::Parse(bad, error));
  bad = file;
  Put(bad, 6, 0xFFFF, 2);
  CHECK(!Sound::Parse(bad, error));
  bad = file;
  bad.pop_back();
  bad.resize(data + 8);
  CHECK(!Sound::Parse(bad, error));
}

static void TestInfo() {
  std::string error;
  Bytes file(100, 0);
  Put(file, 0, 1234, 4);
  Put(file, 16, 3, 4);
  Put(file, 20, 0x24, 4);
  Put(file, 0x18, 95, 4);
  Put(file, 0x1C, 0x3F000000, 4); // 0.5
  Put(file, 0x48, 1, 4);
  Put(file, 0x2C, 0x41200000, 4); // 10
  Put(file, 0x44, 0x3E800000, 4); // 0.25
  const auto sample = SoundInfo::Parse(file, error);
  CHECK(sample && sample->HasData() && sample->dataNumber == 1234 && sample->category == SoundInfo::Category::Effects);
  CHECK(sample && sample->volume == 0.5f && sample->priority == 95 && sample->plays == 1 && sample->isPlaced);
  CHECK(sample && sample->pitchStep == 10 && sample->fadeIn == 0 && sample->fadeOut == 0.25f && !sample->playsAtStop);

  // A random list with one condition
  Bytes list(0x60 + 8 + 2 * 12, 0);
  Put(list, 4, 130, 4);
  Put(list, 0x4C, 2, 4);
  Put(list, 0x50, 1, 4);
  Put(list, 0x54, 0x40A00000, 4); // 5
  Put(list, 0x60, 7, 4);
  Put(list, 0x64, 11, 4);
  Put(list, 0x68, 11, 4);
  Put(list, 0x6C, 100, 4);
  Put(list, 0x70, 2, 4);
  Put(list, 0x74, 12, 4);
  Put(list, 0x78, 50, 4);
  Put(list, 0x7C, 3, 4);
  const auto random = SoundInfo::Parse(list, error);
  CHECK(random && !random->HasData() && random->members.size() == 2 && random->conditions == std::vector<int>{7});
  CHECK(random && random->conditionValues == std::vector<int>{11} && random->delay == 5 && random->delayVariance == 0);
  CHECK(random && random->members[1].number == 12 && random->members[1].weight == 50 && random->members[1].values == std::vector<int>{3});
  for (std::size_t size = 0; size < list.size(); ++size)
    CHECK(!SoundInfo::Parse(Bytes(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(size)), error));
  for (const std::size_t at : {4, 16, 0x4C, 0x50}) {
    Bytes bad = list;
    Put(bad, at, 0xFFFFFFFF, 4);
    CHECK(!SoundInfo::Parse(bad, error));
  }
}

static void TestNames() {
  const auto names = vexxed::ParseSoundNames("// IID_VexxLand\r\n#define  IID_0006104_MenuMusic   /* Digital Stream */  6104\r\n"
                                             "#define Music 1\n#define IID_00061\n#define IID_0000001_null");
  CHECK(names.size() == 2 && names.at("MenuMusic") == 6104 && names.at("null") == 1);
}

int main() {
  TestDecoding();
  TestStereo();
  TestInfo();
  TestNames();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures == 0 ? 0 : 1;
}
