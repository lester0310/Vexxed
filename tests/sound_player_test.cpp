// Tests of the lists of sounds, with lists made here.
#include "audio/sound_player.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <vector>

using vexxed::Mixer;
using vexxed::Sound;
using vexxed::SoundChooser;
using vexxed::SoundInfo;
using vexxed::SoundPlayer;
using Type = SoundInfo::Type;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static SoundInfo List(Type type, std::vector<SoundInfo::Member> members, bool hasCondition = false) {
  SoundInfo info;
  info.type = type;
  info.members = std::move(members);
  if (hasCondition) {
    info.conditions = {0};
    info.conditionValues = {0};
  }
  return info;
}

static void TestChooser() {
  SoundChooser::Random random(7);
  const std::vector<SoundInfo::Member> four{{1, 100, {}}, {2, 100, {}}, {3, 100, {}}, {4, 100, {}}};
  CHECK((SoundChooser().Choose(List(Type::List, four), {}, random) == std::vector<std::size_t>{0, 1, 2, 3}));

  // No repeats until all were used, and not always the same order
  const auto flat = List(Type::FlatRandom, four);
  SoundChooser chooser;
  std::set<std::vector<std::size_t>> orders;
  for (int round = 0; round < 50; ++round) {
    std::vector<std::size_t> order;
    for (int i = 0; i < 4; ++i)
      order.push_back(chooser.Choose(flat, {}, random).at(0));
    CHECK(std::set<std::size_t>(order.begin(), order.end()).size() == 4);
    orders.insert(order);
  }
  CHECK(orders.size() > 10);

  // In turn
  const auto sequence = List(Type::Sequence, four);
  SoundChooser inTurn;
  for (std::size_t i = 0; i < 9; ++i)
    CHECK(inTurn.Choose(sequence, {}, random) == std::vector<std::size_t>{i % 4});

  // Weights
  const auto weighted = List(Type::Random, {{1, 300, {}}, {2, 100, {}}, {3, 0, {}}});
  std::map<std::size_t, int> counts;
  for (int i = 0; i < 4000; ++i)
    ++counts[SoundChooser().Choose(weighted, {}, random).at(0)];
  CHECK(counts[0] > 2850 && counts[0] < 3150 && counts[2] == 0);

  // Conditions: 0 fits to all
  const auto grounds = List(Type::FlatRandom, {{1, 100, {3}}, {2, 100, {3}}, {3, 100, {9}}, {4, 100, {0}}}, true);
  SoundChooser steps;
  for (int i = 0; i < 30; ++i) {
    CHECK(steps.Choose(grounds, {3}, random).at(0) != 2);
    CHECK(steps.Choose(grounds, {9}, random).at(0) >= 2);
    CHECK(steps.Choose(grounds, {5}, random).at(0) == 3);
  }
  std::set<std::size_t> all;
  for (int i = 0; i < 4; ++i)
    all.insert(steps.Choose(grounds, {0}, random).at(0));
  CHECK(all.size() == 4);
  CHECK(steps.Choose(List(Type::Random, {{1, 100, {3}}}, true), {9}, random).empty());

  CHECK(vexxed::GroundSound(0) == 1 && vexxed::GroundSound(1) == 2 && vexxed::GroundSound(0x90) == 9 && vexxed::GroundSound(0x10000) == 1);
}

struct World {
  std::map<int, SoundInfo> infos;
  int read = 0;
  Mixer mixer{48000};
  SoundPlayer player{mixer,
                     {[this](int number) {
                        const auto found = infos.find(number);
                        return found == infos.end() ? std::nullopt : std::optional(found->second);
                      },
                      [this](int number) {
                        ++read;
                        Sound sound;
                        sound.rate = 48000;
                        sound.samples.assign(4800, static_cast<std::int16_t>(number));
                        return std::optional(sound);
                      }}};

  SoundInfo& Add(int number, int level) { // whose sound always has this level
    SoundInfo info;
    info.type = Type::Sample;
    info.dataNumber = level;
    info.balance = -1;
    return infos[number] = info;
  }
  // The level on the left side at the end of so many frames
  float Mix(std::size_t frames) {
    std::vector<float> out(2 * frames);
    mixer.Mix(out.data(), frames);
    return out[2 * frames - 2] * 32768;
  }
};

static bool IsNear(float a, float b) { return std::abs(a - b) < 2; }

static void TestPlaying() {
  World world;
  world.Add(1, 10000);
  world.Add(2, 1000).volume = 0.5f;
  world.infos[10] = List(Type::List, {{1, 100, {}}, {2, 100, {}}, {3, 100, {}}}); // number 3 does not exist
  world.infos[10].volume = 0.5f;
  world.infos[11] = List(Type::Random, {{10, 100, {}}});
  world.player.Load(11);
  CHECK(world.read == 2);
  CHECK(world.player.Play(99) == 0 && world.player.Play(3) == 0);
  SoundPlayer::Options options;
  options.volume = 0.8f;
  const auto playing = world.player.Play(11, options);
  CHECK(world.player.IsPlaying(playing) && world.read == 2);
  CHECK(IsNear(world.Mix(1000), (10000 + 500) * 0.5f * 0.8f)); // the volumes of the lists count too
  world.player.SetVolume(playing, 0.5f);
  CHECK(IsNear(world.Mix(1000), (10000 + 500) * 0.5f * 0.4f));
  world.Mix(4000);
  world.player.Update(0.1f);
  CHECK(!world.player.IsPlaying(playing));

  // Until it is stopped, with the fade that it has
  world.Add(4, 8000).plays = 0;
  world.infos[4].fadeOut = 0.1f;
  const auto music = world.player.Play(4);
  world.Mix(20000);
  world.player.Update(0.4f);
  CHECK(world.player.IsPlaying(music));
  world.player.Stop(music);
  CHECK(!world.player.IsPlaying(music) && IsNear(world.Mix(2400), 4000) && world.Mix(4800) == 0);
  const auto again = world.player.Play(4);
  world.player.Stop(again, 0.0f);
  CHECK(world.Mix(2400) == 0);
}

static void TestGround() {
  World world;
  world.Add(1, 1000);
  world.Add(2, 2000);
  world.infos[10] = List(Type::FlatRandom, {{1, 100, {3}}, {2, 100, {9}}}, true);
  for (int i = 0; i < 10; ++i) {
    SoundPlayer::Options options;
    options.ground = i % 2 == 0 ? 3 : 9;
    world.player.Play(10, options);
    CHECK(IsNear(world.Mix(1000), i % 2 == 0 ? 1000.0f : 2000.0f));
    world.Mix(4800);
    world.player.Update(0.1f);
  }
  SoundPlayer::Options wood;
  wood.ground = 11;
  CHECK(world.player.Play(10, wood) == 0);
}

// A list has the same words in all languages. Only one of them may speak.
static void TestLanguage() {
  World world;
  const std::vector<std::pair<int, int>> voices{{1, 1}, {2, 3}, {3, 4}, {4, 7}, {5, 6}}; // sound, language
  std::vector<SoundInfo::Member> members;
  for (const auto& [sound, language] : voices) {
    world.Add(sound, sound * 1000);
    members.push_back({sound, 100, {language}});
  }
  world.infos[10] = List(Type::List, members, true);
  world.infos[10].conditions = {static_cast<int>(vexxed::SoundCondition::Language)};
  const auto hear = [&] {
    world.player.Play(10);
    const float level = world.Mix(1000);
    world.Mix(4800);
    world.player.Update(0.1f);
    return level;
  };
  world.player.Load(10);
  CHECK(world.read == 1); // the others are not needed
  CHECK(IsNear(hear(), 1000)); // English, although nobody has said so
  for (const auto& [sound, language] : voices) {
    world.player.SetLanguage(language);
    CHECK(IsNear(hear(), static_cast<float>(sound * 1000)));
  }
  for (const int other : {2, 5, 0}) { // British, Japanese, none
    world.player.SetLanguage(other);
    CHECK(IsNear(hear(), 1000));
  }
}

static void TestVariance() {
  World world;
  SoundInfo& info = world.Add(1, 10000);
  info.volumeVariance = 0.2f;
  float low = 1e9f, high = 0;
  for (int i = 0; i < 300; ++i) {
    world.player.Play(1);
    const float level = world.Mix(1000);
    low = std::min(low, level);
    high = std::max(high, level);
    world.Mix(4800);
    world.player.Update(0.1f);
  }
  CHECK(low >= 8998 && low < 9200 && high <= 10001 && high > 9900);

  // The pitch changes in steps, and with it how long the sound takes: 1200 cents are twice as fast.
  world.Add(2, 5000).pitchVariance = 2400;
  world.infos[2].pitchStep = 1200;
  std::set<int> lengths;
  for (int i = 0; i < 60; ++i) {
    world.player.Play(2);
    int length = 0;
    while (world.mixer.CountPlaying() > 0) {
      world.Mix(64);
      ++length;
    }
    lengths.insert(length);
  }
  CHECK((lengths == std::set<int>{38, 75, 150}));
}

static void TestRepeatingLists() {
  World world;
  world.Add(1, 1000);
  // Chooses again when the last one has ended
  world.infos[10] = List(Type::Random, {{1, 100, {}}});
  world.infos[10].plays = 0;
  const auto playing = world.player.Play(10);
  for (int i = 0; i < 5; ++i) {
    CHECK(IsNear(world.Mix(1000), 1000));
    world.Mix(4800);
    world.player.Update(0.1f);
  }
  world.player.Stop(playing, 0.0f);
  world.Mix(1000);
  world.player.Update(1);
  CHECK(world.mixer.CountPlaying() == 0);
  // With a delay
  world.infos[11] = world.infos[10];
  world.infos[11].delay = 5;
  world.player.Play(11);
  world.Mix(4801);
  world.player.Update(4);
  CHECK(world.mixer.CountPlaying() == 0);
  world.player.Update(1.1f);
  CHECK(world.mixer.CountPlaying() == 1);

  // One that is only heard when the list stops
  World other;
  other.Add(1, 1000).plays = 0;
  other.Add(2, 3000).playsAtStop = true;
  other.infos[10] = List(Type::List, {{1, 100, {}}, {2, 100, {}}});
  const auto engine = other.player.Play(10);
  CHECK(IsNear(other.Mix(1000), 1000));
  other.player.Stop(engine);
  CHECK(IsNear(other.Mix(1000), 3000));
  other.Mix(4800);
  CHECK(other.mixer.CountPlaying() == 0);
}

static void TestDamagedLists() {
  World world;
  world.infos[1] = List(Type::List, {{1, 100, {}}}); // a list in itself
  world.infos[2] = List(Type::Random, {});
  CHECK(world.player.Play(1) == 0 && world.player.Play(2) == 0);
  world.player.Load(1);
}

static void TestRampsAndModifiers() {
  CHECK(vexxed::GroundModifier(0) == 1 && vexxed::GroundModifier(1u << 16) == 2 && vexxed::GroundModifier(1u << 20) == 6);

  // Volume and balance ramp smoothly across Update calls.
  World world;
  world.Add(1, 20000).plays = 0;
  world.infos[1].balance = 0;
  const auto playing = world.player.Play(1);
  world.player.SetVolume(playing, 0.2f, 1.0f);
  world.player.Update(0.5f);
  const float mid = world.Mix(256);
  world.player.Update(0.5f);
  const float end = world.Mix(256);
  // Center balance mono gain is cos(pi/4) ~= 0.7071.
  CHECK(mid > end && end > 0 && std::abs(mid - 20000 * 0.6f * 0.7071f) < 250 && std::abs(end - 20000 * 0.2f * 0.7071f) < 250);

  // Balance shifts audio to the right channel.
  world.player.SetBalance(playing, 1.0f);
  std::vector<float> stereo(1024);
  world.mixer.Mix(stereo.data(), 512);
  world.mixer.Mix(stereo.data(), 512);
  CHECK(std::abs(stereo[1022]) < 0.001f && std::abs(stereo[1023]) > 0.05f);
}

int main() {
  TestRampsAndModifiers();
  TestChooser();
  TestPlaying();
  TestGround();
  TestLanguage();
  TestVariance();
  TestRepeatingLists();
  TestDamagedLists();
  if (failures == 0)
    std::printf("All sound player tests passed\n");
  return failures == 0 ? 0 : 1;
}
