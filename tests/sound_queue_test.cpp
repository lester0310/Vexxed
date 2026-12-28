// Tests of the queue for sound that is made while it plays.
#include "audio/mixer.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static std::vector<std::int16_t> Same(std::size_t frames, std::int16_t left, std::int16_t right) {
  std::vector<std::int16_t> samples;
  for (std::size_t i = 0; i < frames; ++i) {
    samples.push_back(left);
    samples.push_back(right);
  }
  return samples;
}

int main() {
  Mixer mixer(48000);
  SoundQueue& queue = mixer.Queue();
  std::vector<float> out(2 * 4800);
  mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() == 0 && queue.IsEmpty() && out[100] == 0);

  // 32000 samples a second become 48000.
  CHECK(queue.Start(32000, 0.5f) == 0);
  for (int i = 0; i < 5; ++i)
    queue.Add(Same(1280, 16384, -8192));
  mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() == 4800 && !queue.IsEmpty());
  CHECK(std::abs(out[9000] - 0.25f) < 0.001f && std::abs(out[9001] + 0.125f) < 0.001f && std::abs(out[0]) < 0.01f);
  mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() == 9600 && queue.IsEmpty()); // exactly 0.2 seconds
  mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() == 9600 && out[0] == 0);

  // A pause keeps the place.
  const std::uint64_t start = queue.Start(48000, 1);
  CHECK(start == 9600);
  queue.Add(Same(48000, 16384, 16384));
  mixer.SetPaused(true);
  mixer.Mix(out.data(), 4800);
  const std::uint64_t still = queue.Played();
  mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() == still && still < start + 4800 && out[5000] == 0);
  mixer.SetPaused(false);
  mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() == still + 4800 && std::abs(out[9000] - 0.5f) < 0.001f);

  // Pausing the queue itself also keeps the place, without pausing the whole mixer.
  queue.SetPaused(true);
  mixer.Mix(out.data(), 4800);
  const std::uint64_t pausedAt = queue.Played();
  mixer.Mix(out.data(), 4800);
  CHECK(queue.IsPaused() && queue.Played() == pausedAt && out[4000] == 0);
  queue.SetPaused(false);
  mixer.Mix(out.data(), 4800);
  CHECK(!queue.IsPaused() && queue.Played() == pausedAt + 4800 && std::abs(out[9000] - 0.5f) < 0.001f);

  // Something new replaces what is left, without a jump in the sound.
  const std::uint64_t next = queue.Start(48000, 1);
  queue.Add(Same(4800, -16384, -16384));
  float before = out[2 * 4799], largest = 0;
  mixer.Mix(out.data(), 4800);
  for (std::size_t i = 0; i < 4800; ++i) {
    largest = std::max(largest, std::abs(out[2 * i] - before));
    before = out[2 * i];
  }
  CHECK(largest < 0.01f && std::abs(before + 0.5f) < 0.001f);
  CHECK(queue.Played() > next && queue.Played() <= next + 4800);
  queue.Stop();
  mixer.Mix(out.data(), 4800);
  CHECK(queue.IsEmpty() && out[9000] == 0);

  // Too much is lost, but nothing else happens.
  queue.Start(48000, 1);
  queue.Add(Same(500000, 100, 100));
  while (!queue.IsEmpty())
    mixer.Mix(out.data(), 4800);
  CHECK(queue.Played() > 48000 && queue.Played() < 500000);

  std::printf("%s\n", failures == 0 ? "All tests passed" : "Tests failed");
  return failures == 0 ? 0 : 1;
}
