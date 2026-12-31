// Tests command-line options and pure app helpers.
#include "app/frame_overlay.hpp"
#include "app/menu_part.hpp"
#include "app/options.hpp"
#include "audio/mixer.hpp"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::printf("Line %d: this is wrong: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while (false)

static bool Parse(std::vector<std::string> args, Options& out) {
  std::vector<char*> argv;
  argv.reserve(args.size());
  for (std::string& arg : args)
    argv.push_back(arg.data());
  return ReadOptions(static_cast<int>(argv.size()), argv.data(), out);
}

static void TestDefaultMenu() {
  Options options;
  CHECK(Parse({"vexxed"}, options));
  CHECK(options.menu == kFirstMenu);
  CHECK(options.HasSound());
  CHECK(!options.HasMusic());
}

static void TestLevelPlayAndFlags() {
  Options options;
  CHECK(Parse({"vexxed", "game.rvz", "--level", "data/levels/ac1.atr", "--play", "--window", "800,600",
               "--from", "1,2,3,90", "--hour", "12", "--value", "game,7,42", "--menu", "-"}, options));
  CHECK(options.disc == "game.rvz");
  CHECK(options.level == "data/levels/ac1.atr");
  CHECK(options.play);
  CHECK(options.menu.empty());
  CHECK(options.window.has_value() && *options.window == (std::array<std::uint32_t, 2>{800, 600}));
  CHECK(options.from.has_value() && options.from->position[0] == 1 && options.from->position[1] == 2 &&
        options.from->position[2] == 3 && options.from->degrees == 90);
  CHECK(options.hour.has_value() && *options.hour == 12);
  CHECK(options.values.size() == 2);
  CHECK(options.values[1].first == (LevelLinks::SavedValues::key_type{"data\\history\\game.hst", 7}));
  CHECK(options.values[1].second == 42);
  CHECK(options.HasMusic());
}

// Two runs for a check must give the same result, so their frames must not last as long as the computer happens to need.
static void TestRunsThatRepeat() {
  Options counted, traced, played, shown;
  CHECK(Parse({"vexxed", "game.rvz", "--headless", "--frames", "600"}, counted));
  CHECK(HasFixedStep(counted));
  CHECK(Parse({"vexxed", "game.rvz", "--trace", "trace.tsv"}, traced));
  CHECK(HasFixedStep(traced));
  CHECK(Parse({"vexxed", "game.rvz"}, played));
  CHECK(!HasFixedStep(played));
  CHECK(Parse({"vexxed", "game.rvz", "--frames", "600"}, shown)); // in a window, it plays at the speed of the screen
  CHECK(!HasFixedStep(shown));
}

static void TestInvalidOptions() {
  Options a, b, c, d;
  CHECK(!Parse({"vexxed", "--play"}, a));
  CHECK(!Parse({"vexxed", "--window", "0,480"}, b));
  CHECK(!Parse({"vexxed", "--unknown"}, c));
  CHECK(!Parse({"vexxed", "--level"}, d));
}

static void TestBenchmarkControls() {
  const CameraControls f0 = BenchmarkControls(0);
  CHECK(f0.forward == 1 && f0.turnRight > 0 && !f0.jump && !f0.jumpHeld);
  const CameraControls f150 = BenchmarkControls(150);
  CHECK(f150.turnRight < 0);
  const CameraControls f45 = BenchmarkControls(45);
  CHECK(f45.jump && f45.jumpHeld);
  const CameraControls f59 = BenchmarkControls(59);
  CHECK(!f59.jump && f59.jumpHeld);
  const CameraControls f60 = BenchmarkControls(60);
  CHECK(!f60.jump && !f60.jumpHeld);
}

static void TestMenuAudioHelpers() {
  LevelLinks::SavedValues saved;
  CHECK(AllowsRumble(saved));
  saved[{"data\\history\\options.hst", 17}] = 0;
  CHECK(AllowsRumble(saved));
  saved[{"data\\history\\options.hst", 17}] = 1;
  CHECK(!AllowsRumble(saved));

  saved[{"data\\history\\options.hst", 7}] = 1300;
  saved[{"data\\history\\options.hst", 8}] = 2600;
  saved[{"data\\history\\options.hst", 11}] = 650;
  saved[{"data\\history\\options.hst", 15}] = 0;
  Mixer mixer(48000);
  SetVolumes(saved, mixer);
}

int main() {
  TestDefaultMenu();
  TestLevelPlayAndFlags();
  TestRunsThatRepeat();
  TestInvalidOptions();
  TestBenchmarkControls();
  TestMenuAudioHelpers();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
