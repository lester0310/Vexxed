// Tests of the calculation behind the frame times.
#include "video/frame_times.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>

using vexxed::FrameTimes;
using Seconds = FrameTimes::Seconds;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(double a, double b) { return std::fabs(a - b) < 0.0001; }

int main() {
  constexpr auto kDrawing = static_cast<std::size_t>(FrameTimes::Part::Drawing);
  FrameTimes times;
  CHECK(times.Summarize(10).frames == 0);

  // 100 frames of 10 ms, and one that is slow
  for (int i = 0; i < 101; ++i) {
    times.Add(FrameTimes::Part::Drawing, Seconds(0.001)); // two blocks of one part
    times.Add(FrameTimes::Part::Drawing, Seconds(i == 50 ? 0.102 : 0.001));
    times.Add(FrameTimes::Part::Waiting, Seconds(0.004));
    times.EndFrame(Seconds(i == 50 ? 0.111 : 0.010));
  }
  auto summary = times.Summarize(1000);
  CHECK(summary.frames == 101);
  CHECK(Near(summary.parts[kDrawing].average, 3) && Near(summary.parts[kDrawing].slow, 2)); // one slow frame is left out
  CHECK(Near(summary.whole.average, 11) && Near(summary.whole.slow, 10));
  CHECK(Near(summary.work.average, 7));

  // Only the last frames, without the slow one
  summary = times.Summarize(20);
  CHECK(summary.frames == 20 && Near(summary.whole.average, 10));

  // Old frames are forgotten
  for (std::size_t i = 0; i < FrameTimes::kKept; ++i)
    times.EndFrame(Seconds(0.002));
  summary = times.Summarize(10000);
  CHECK(summary.frames == FrameTimes::kKept && Near(summary.whole.average, 2) && Near(summary.parts[kDrawing].average, 0));
  CHECK(FrameTimes::Table(summary).find("Frame         2.00 ms") != std::string::npos);

  times.Clear();
  CHECK(times.Summarize(10).frames == 0);
  {
    const FrameTimes::Timer timer(times, FrameTimes::Part::Movement);
    const auto start = std::chrono::steady_clock::now(); // an empty block can be too short for the clock
    while (std::chrono::steady_clock::now() - start < std::chrono::microseconds(10)) {
    }
  }
  times.EndFrame(Seconds(1));
  CHECK(times.Summarize(1).parts[0].average > 0);

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
