// Tests of the mixer with sounds made here. Nothing is heard: the mix is only looked at.
#include "audio/mixer.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

using vexxed::Mixer;
using vexxed::Sound;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr std::uint32_t kRate = 48000;

static bool IsNear(float a, float b, float distance = 0.0005f) { return std::abs(a - b) <= distance; }

static std::shared_ptr<const Sound> Make(std::vector<std::int16_t> samples, std::uint32_t rate = kRate, std::size_t channels = 1) {
  Sound sound;
  sound.channels = channels;
  sound.rate = rate;
  sound.samples = std::move(samples);
  return std::make_shared<const Sound>(std::move(sound));
}

static std::shared_ptr<const Sound> Constant(std::size_t length, std::int16_t value = 16384) {
  return Make(std::vector<std::int16_t>(length, value));
}

static std::shared_ptr<const Sound> Wave(float frequency, std::size_t length, std::uint32_t rate, float volume = 0.5f) {
  std::vector<std::int16_t> samples;
  for (std::size_t i = 0; i < length; ++i)
    samples.push_back(static_cast<std::int16_t>(32767 * volume * std::sin(6.2831853f * frequency * static_cast<float>(i) / static_cast<float>(rate))));
  return Make(std::move(samples), rate);
}

static std::vector<float> Mix(Mixer& mixer, std::size_t frames) {
  std::vector<float> out(2 * frames, 9.0f);
  mixer.Mix(out.data(), frames);
  return out;
}

// The largest step from one frame to the next, on the left side
static float LargestStep(const std::vector<float>& mix, float before) {
  float largest = 0;
  for (std::size_t i = 0; i < mix.size(); i += 2) {
    largest = std::max(largest, std::abs(mix[i] - before));
    before = mix[i];
  }
  return largest;
}

static Mixer::Start StartOf(std::shared_ptr<const Sound> sound, bool repeats = false) {
  Mixer::Start start;
  start.sound = std::move(sound);
  start.repeats = repeats;
  return start;
}

static void TestGains() {
  const auto middle = Mixer::FindGains(1, 0, false);
  CHECK(IsNear(middle.left, 0.7071f) && IsNear(middle.right, 0.7071f));
  const auto left = Mixer::FindGains(0.5f, -1, false), right = Mixer::FindGains(0.5f, 1, false);
  CHECK(IsNear(left.left, 0.5f) && IsNear(left.right, 0) && IsNear(right.left, 0) && IsNear(right.right, 0.5f));
  const auto stereo = Mixer::FindGains(1, 0, true), side = Mixer::FindGains(1, 0.5f, true);
  CHECK(IsNear(stereo.left, 0.7f) && IsNear(stereo.right, 0.7f) && IsNear(side.left, 0.5f) && IsNear(side.right, 0.85f));
  const auto bad = Mixer::FindGains(std::nanf(""), std::nanf(""), false);
  CHECK(bad.left == 0 && bad.right == 0);
}

static void TestOneSound() {
  Mixer mixer(kRate);
  CHECK(mixer.Play({}) == 0 && mixer.Play(StartOf(Make({}))) == 0);
  auto start = StartOf(Make({1000, 2000, 3000, -4000, 5000}));
  start.balance = -1;
  const auto voice = mixer.Play(start);
  CHECK(voice != 0 && mixer.IsPlaying(voice) && mixer.CountPlaying() == 1);
  // At the same speed, the samples come out as they are.
  const auto mix = Mix(mixer, 8);
  CHECK(IsNear(mix[0], 1000 / 32768.0f) && IsNear(mix[2], 2000 / 32768.0f) && IsNear(mix[6], -4000 / 32768.0f) && IsNear(mix[8], 5000 / 32768.0f));
  CHECK(IsNear(mix[1], 0) && mix[10] == 0 && mix[14] == 0);
  CHECK(!mixer.IsPlaying(voice) && mixer.CountPlaying() == 0);
  const std::weak_ptr<const Sound> sound = start.sound;
  start.sound.reset();
  CHECK(!sound.expired());
  mixer.FreeEnded();
  CHECK(sound.expired());
  // An old number does not stop a new sound.
  const auto next = mixer.Play(StartOf(Constant(1000)));
  mixer.Stop(voice);
  CHECK(next != voice && mixer.IsPlaying(next));
}

static void TestSpeed() {
  // 440 Hz stay 440 Hz: count how often the sound crosses zero in one second.
  const auto count = [](std::uint32_t rate, float pitch) {
    Mixer mixer(kRate);
    auto start = StartOf(Wave(440, rate * 4, rate));
    start.pitch = pitch;
    mixer.Play(start);
    const auto mix = Mix(mixer, kRate);
    int crossings = 0;
    for (std::size_t i = 2; i < mix.size(); i += 2)
      crossings += (mix[i] >= 0) != (mix[i - 2] >= 0) ? 1 : 0;
    return crossings;
  };
  CHECK(std::abs(count(kRate, 0) - 880) <= 2 && std::abs(count(12000, 0) - 880) <= 2 && std::abs(count(31999, 0) - 880) <= 2);
  CHECK(std::abs(count(24000, 1200) - 1760) <= 2 && std::abs(count(24000, -1200) - 440) <= 2);

  // A sound with half the samples takes as long as it should, and stays close to the real wave.
  Mixer mixer(kRate);
  auto start = StartOf(Wave(500, 12000, 24000));
  start.balance = -1;
  const auto voice = mixer.Play(start);
  const auto mix = Mix(mixer, 23990);
  CHECK(mixer.IsPlaying(voice));
  float worst = 0;
  for (std::size_t i = 2; i < 23000; ++i) // the first samples lie between silence and the wave
    worst = std::max(worst, std::abs(mix[2 * i] - 0.5f * std::sin(6.2831853f * 500 * static_cast<float>(i) / kRate)));
  CHECK(worst < 0.002f);
  Mix(mixer, 20);
  CHECK(!mixer.IsPlaying(voice));
}

static void TestRepeats() {
  Mixer mixer(kRate);
  // 100 whole waves: the repeat must not be heard.
  auto start = StartOf(Wave(480, 10000, kRate), true);
  start.balance = -1;
  const auto voice = mixer.Play(start);
  const auto mix = Mix(mixer, 100000);
  CHECK(mixer.IsPlaying(voice));
  CHECK(LargestStep(mix, 0) < 0.5f * 6.2831853f * 480 / kRate * 1.02f);
  CHECK(IsNear(mix[2 * 90025], mix[2 * 25], 0.001f));

  // Only a part repeats: 1 2 3 4 3 4 3 4
  Sound part;
  part.rate = kRate;
  part.samples = {1000, 2000, 3000, 4000, 9000};
  part.repeats = true;
  part.repeatStart = 2;
  part.repeatEnd = 4;
  Mixer second(kRate);
  start = StartOf(std::make_shared<const Sound>(part));
  start.balance = -1;
  second.Play(start);
  const auto parts = Mix(second, 200);
  CHECK(IsNear(parts[2], 2000 / 32768.0f) && IsNear(parts[6], 4000 / 32768.0f) && IsNear(parts[8], 3000 / 32768.0f) &&
        IsNear(parts[2 * 199], 4000 / 32768.0f));
  part.repeatEnd = 6; // longer than the sound
  CHECK(second.Play(StartOf(std::make_shared<const Sound>(part))) == 0);
}

static void TestFades() {
  Mixer mixer(kRate);
  auto start = StartOf(Constant(1000), true);
  start.balance = -1;
  auto voice = mixer.Play(start);
  float before = Mix(mixer, 1000).at(1998);
  CHECK(IsNear(before, 0.5f));
  mixer.SetVolume(voice, 0.2f, -1);
  auto mix = Mix(mixer, 1000);
  CHECK(LargestStep(mix, before) < 0.02f && IsNear(mix[1998], 0.1f));
  // A stop without a fade is still short, but does not click.
  mixer.Stop(voice);
  CHECK(!mixer.IsPlaying(voice));
  mix = Mix(mixer, 1000);
  CHECK(LargestStep(mix, 0.1f) < 0.01f && IsNear(mix[2 * 100], 0.06f, 0.02f) && mix[2 * 400] == 0);
  // Slow ones
  start.fadeIn = 0.1f;
  voice = mixer.Play(start);
  mix = Mix(mixer, 9600);
  CHECK(IsNear(mix[0], 0) && IsNear(mix[2 * 2400], 0.25f, 0.002f) && IsNear(mix[2 * 9599], 0.5f));
  mixer.Stop(voice, 0.1f);
  mix = Mix(mixer, 9600);
  CHECK(IsNear(mix[2 * 2400], 0.25f, 0.002f) && mix[2 * 9599] == 0 && mixer.CountPlaying() == 0);
  // The volumes of a category and of everything
  start.fadeIn = 0;
  start.category = vexxed::SoundInfo::Category::Music;
  mixer.Play(start);
  Mix(mixer, 64);
  mixer.SetVolume(vexxed::SoundInfo::Category::Music, 0.5f);
  mixer.SetVolume(vexxed::SoundInfo::Category::Speech, 0);
  mix = Mix(mixer, 9600);
  CHECK(LargestStep(mix, 0.5f) < 0.02f && IsNear(mix[2 * 9599], 0.25f));
  mixer.SetVolume(0.5f);
  CHECK(IsNear(Mix(mixer, 9600)[2 * 9599], 0.125f));
}

static void TestPause() {
  Mixer mixer(kRate);
  std::vector<std::int16_t> rising(20000);
  for (std::size_t i = 0; i < rising.size(); ++i)
    rising[i] = static_cast<std::int16_t>(i);
  auto start = StartOf(Make(rising));
  start.balance = -1;
  const auto voice = mixer.Play(start);
  const float before = Mix(mixer, 4800)[2 * 4799];
  mixer.SetPaused(true);
  auto mix = Mix(mixer, 48000);
  CHECK(LargestStep(mix, before) < 0.01f && mix[2 * 47999] == 0 && mixer.IsPlaying(voice));
  mixer.SetPaused(false);
  mix = Mix(mixer, 4800);
  CHECK(mix[2 * 4799] > before && mix[2 * 4799] < 0.5f); // it went on where it was
  mixer.Hold(voice, true); // the same for this one only
  const float held = mix[2 * 4799];
  mix = Mix(mixer, 48000);
  CHECK(LargestStep(mix, held) < 0.02f && mix[2 * 47999] == 0 && mixer.IsPlaying(voice));
  mixer.Hold(voice, false);
  mix = Mix(mixer, 480);
  CHECK(mix[2 * 479] > held && mix[2 * 479] < held + 0.05f);
  mixer.Hold(voice, true);
  Mix(mixer, 64);
  mixer.Stop(voice);
  Mix(mixer, 64);
  mixer.FreeEnded();
  CHECK(mixer.CountPlaying() == 0);
}

static void TestLimit() {
  Mixer mixer(kRate);
  for (int i = 0; i < 20; ++i) {
    auto start = StartOf(Wave(300 + 40 * static_cast<float>(i), 48000, kRate, 1), true);
    CHECK(mixer.Play(start) != 0);
  }
  const auto mix = Mix(mixer, 48000);
  float peak = 0;
  std::size_t cut = 0;
  for (const float value : mix) {
    peak = std::max(peak, std::abs(value));
    cut += std::abs(value) >= 1 ? 1 : 0;
  }
  CHECK(peak <= 1 && peak > 0.9f && cut < mix.size() / 100);
}

static void TestFull() {
  Mixer mixer(kRate);
  const auto sound = Constant(100);
  std::vector<Mixer::Voice> voices;
  for (std::size_t i = 0; i < Mixer::kVoices; ++i) {
    auto start = StartOf(sound, true);
    start.priority = i == 5 || i == 9 ? 90 : 95;
    voices.push_back(mixer.Play(start));
  }
  Mix(mixer, 64);
  auto start = StartOf(sound, true);
  start.priority = 89;
  CHECK(mixer.CountPlaying() == Mixer::kVoices && mixer.Play(start) == 0);
  start.priority = 95;
  CHECK(mixer.Play(start) != 0 && !mixer.IsPlaying(voices[5]) && mixer.IsPlaying(voices[9]));
  CHECK(mixer.Play(start) != 0 && !mixer.IsPlaying(voices[9]) && mixer.IsPlaying(voices[0]));
  CHECK(mixer.Play(start) != 0 && !mixer.IsPlaying(voices[0]) && mixer.IsPlaying(voices[1])); // the oldest of equal ones
  CHECK(mixer.CountPlaying() == Mixer::kVoices);
  // Many new ones at once, before the audio thread can free a voice
  std::size_t started = 0;
  for (int i = 0; i < 200; ++i)
    started += mixer.Play(start) != 0 ? 1 : 0;
  CHECK(started == Mixer::kVoices - 3 && mixer.CountPlaying() == Mixer::kVoices);
  Mix(mixer, 1000);
  CHECK(mixer.Play(start) != 0);
}

// One thread mixes while the other one starts, changes and stops sounds. Thread sanitizers look at this test.
static void TestThreads() {
  Mixer mixer(kRate);
  std::atomic<bool> isDone{false};
  std::atomic<bool> isValid{true};
  std::thread audio([&] {
    std::vector<float> out(2 * 480);
    while (!isDone.load()) {
      mixer.Mix(out.data(), out.size() / 2);
      for (const float value : out) {
        if (!(std::abs(value) <= 1))
          isValid.store(false);
      }
    }
  });
  std::weak_ptr<const Sound> last;
  for (int i = 0; i < 20000; ++i) {
    auto start = StartOf(Constant(static_cast<std::size_t>(50 + i % 700), 3000), i % 3 == 0);
    last = start.sound;
    start.priority = i % 5;
    const auto voice = mixer.Play(start);
    mixer.SetVolume(voice, 0.5f, 0);
    mixer.SetPitch(voice, static_cast<float>(i % 100));
    if (i % 2 == 0)
      mixer.Stop(voice, i % 4 == 0 ? 0.001f : 0);
    if (i % 16 == 0)
      mixer.FreeEnded();
    if (i % 1000 == 0)
      mixer.SetPaused(i % 2000 == 0);
  }
  isDone.store(true);
  audio.join();
  CHECK(isValid.load());
}

// A sound at the left is as loud at the right if the player has chosen mono.
static void TestMono() {
  for (const bool isMono : {false, true}) {
    Mixer mixer(kRate);
    mixer.SetMono(isMono);
    auto start = StartOf(Wave(300, 48000, kRate, 1), true);
    start.balance = -1;
    CHECK(mixer.Play(start) != 0);
    const auto mix = Mix(mixer, 4800);
    float left = 0, right = 0;
    for (std::size_t i = 0; i + 1 < mix.size(); i += 2) {
      left = std::max(left, std::abs(mix[i]));
      right = std::max(right, std::abs(mix[i + 1]));
    }
    CHECK(left > 0.1f && (isMono ? left == right : right < left / 10));
  }
}

static void TestUnderwater() {
  // High-frequency alternating signal is heavily attenuated underwater, while a dry mix preserves it.
  auto makeHigh = [] {
    std::vector<std::int16_t> samples(4800);
    for (std::size_t i = 0; i < samples.size(); ++i)
      samples[i] = i % 2 == 0 ? 16000 : -16000;
    return std::make_shared<const Sound>(Sound{1, kRate, std::move(samples), true, 0, 4800});
  };
  Mixer dry(kRate), wet(kRate);
  wet.SetUnderwater(true);
  CHECK(dry.Play(StartOf(makeHigh(), true)) != 0);
  CHECK(wet.Play(StartOf(makeHigh(), true)) != 0);
  const auto dryMix = Mix(dry, 9600);
  const auto wetMix = Mix(wet, 9600);
  float dryPeak = 0, wetPeak = 0;
  for (std::size_t i = dryMix.size() * 3 / 4; i < dryMix.size(); i += 2) {
    dryPeak = std::max(dryPeak, std::abs(dryMix[i]));
    wetPeak = std::max(wetPeak, std::abs(wetMix[i]));
  }
  CHECK(dryPeak > 0.2f && wetPeak < dryPeak * 0.25f);
  // Coming back out of the water restores full high-frequency output.
  wet.SetUnderwater(false);
  const auto recovered = Mix(wet, 9600);
  float backPeak = 0;
  for (std::size_t i = recovered.size() * 3 / 4; i < recovered.size(); i += 2)
    backPeak = std::max(backPeak, std::abs(recovered[i]));
  CHECK(backPeak > dryPeak * 0.9f);
}

static void TestCategoryModulators() {
  Mixer mixer(kRate);
  const auto category = static_cast<std::size_t>(vexxed::SoundInfo::Category::Other);
  mixer.SetCategoryPitch(category, 1200); // +1 octave
  mixer.SetCategoryBalance(category, 1.0f); // full right
  CHECK(mixer.CategoryPitch(category) == 1200 && mixer.CategoryBalance(category) == 1.0f && mixer.CategoryVolume(category) == 1.0f);
  auto start = StartOf(Wave(300, 48000, kRate, 1), true);
  start.category = vexxed::SoundInfo::Category::Other;
  start.balance = 0;
  CHECK(mixer.Play(start) != 0);
  const auto mix = Mix(mixer, 4800);
  float left = 0, right = 0;
  for (std::size_t i = 0; i + 1 < mix.size(); i += 2) {
    left = std::max(left, std::abs(mix[i]));
    right = std::max(right, std::abs(mix[i + 1]));
  }
  CHECK(right > 0.1f && left < right / 10);
}

int main() {
  TestCategoryModulators();
  TestUnderwater();
  TestMono();
  TestGains();
  TestOneSound();
  TestSpeed();
  TestRepeats();
  TestFades();
  TestPause();
  TestLimit();
  TestFull();
  TestThreads();
  if (failures == 0)
    std::printf("All mixer tests passed\n");
  return failures == 0 ? 0 : 1;
}
