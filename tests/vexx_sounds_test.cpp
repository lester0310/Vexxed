// Tests which sounds Vexx makes, without the game's files.
#include "player/vexx_sounds.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); \
      ++failures; \
    } \
  } while (false)

namespace {

constexpr int kStep = 84, kJump = 248, kVoice = 5842, kLand = 570, kSlide = 1760, kScuff = 1138, kStone = 9;

// A floor of stone, 200 on each side
SolidWorld Floor(float height = 0) {
  CollisionMesh mesh;
  mesh.corners = {{-100, height, -100}, {-100, height, 100}, {100, height, 100}, {100, height, -100}};
  mesh.materials.push_back({-1, 0, 128});
  mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 1}, {{0, 2, 3}, {0, 1, 0}, 1}};
  mesh.faceLists = {0, 1};
  mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  SolidWorld world;
  world.Place(world.AddMesh(mesh), kNoChange);
  return world;
}

struct Heard {
  int number, ground;
  float volume, pitch;
};

struct Try {
  SolidWorld world;
  VexxSettings settings;
  VexxAnimator::Animations animations;
  VexxAnimator animator;
  Play play;
  VexxSounds sounds;
  std::vector<Heard> heard;
  std::vector<std::uint32_t> stopped;

  explicit Try(float height) : world(Floor()), play({0, height, 0}, 0, -50) {
    Animation animation; // a second of standing still
    animation.bones = 1;
    animation.frames = 31;
    animation.framesPerSecond = 30;
    animation.keys.assign(31, {});
    animations.fill(animation);
    Animation& jump = animations[static_cast<std::size_t>(Clip::Jump)];
    jump.frames = 2; // as in the game
    jump.keys.resize(2);
    settings.Get(Clip::Run).speed = 1;
    settings.Get(Clip::Run).sounds = {{kStep, 0.2f, 0, true, 1}, {kStep, 0.7f, 0, true, 1}};
    settings.Get(Clip::Jump).sounds = {{kJump, 0, 0, false, 1}, {kVoice, 0, 2, false, 1}};
  }
  void Run(float seconds, VexxControls controls, float frame = 1.0f / 60) {
    const VexxSounds::Output output{[&](int number, const SoundPlayer::Options& options) {
                                      heard.push_back({number, options.ground, options.volume, options.pitch});
                                      return static_cast<std::uint32_t>(heard.size());
                                    },
                                    [&](std::uint32_t playing, float) { stopped.push_back(playing); }};
    for (float time = 0; time < seconds; time += frame) {
      play.Update(settings, world, controls, {}, frame);
      animator.Update(animations, settings, play.Get(), frame);
      sounds.Update(play, animator, output);
      controls.jump = false;
    }
  }
  long Count(int number) const {
    return std::count_if(heard.begin(), heard.end(), [&](const Heard& sound) { return sound.number == number; });
  }
  void Forget() { heard.clear(), stopped.clear(); }
};

constexpr VexxControls kStand{}, kRun{0, 1, false, false}, kJumps{0, 0, true, true};

} // namespace

static void TestSteps() {
  Try t(1);
  t.Run(1, kStand);
  CHECK(t.heard.size() == 1 && t.Count(kLand) == 1 && t.heard[0].ground == kStone); // he starts in the air
  t.Run(2, kRun);
  t.Forget();
  t.Run(5, kRun);
  // Two in a second, and all on stone
  CHECK(t.Count(kStep) >= 9 && t.Count(kStep) <= 11 && t.heard.size() == static_cast<std::size_t>(t.Count(kStep)));
  CHECK(std::all_of(t.heard.begin(), t.heard.end(), [](const Heard& sound) { return sound.ground == kStone; }));
  // As many if the pictures come slowly
  t.Forget();
  t.Run(5, kRun, 0.09f);
  CHECK(t.Count(kStep) >= 9 && t.Count(kStep) <= 11);
  t.Forget();
  t.Run(2, kStand);
  CHECK(t.Count(kStep) <= 1 && t.Count(kScuff) == 1); // he skids
}

static void TestJumps() {
  Try t(1);
  t.Run(1, kStand);
  t.Forget();
  t.Run(0.2f, kJumps); // the sounds do not repeat while he rises
  CHECK(t.heard.size() == 2 && t.Count(kJump) == 1 && t.Count(kVoice) == 1);
  for (const bool isHeld : {false, true}) { // his voice is deeper while something holds him
    Try other(1);
    other.Run(1, kStand);
    other.Forget();
    other.play.Hold(isHeld);
    other.Run(0.2f, kJumps);
    const auto voice = std::find_if(other.heard.begin(), other.heard.end(), [](const Heard& sound) { return sound.number == kVoice; });
    CHECK(voice != other.heard.end() && voice->pitch == (isHeld ? -600 : 0));
  }
  t.Run(2, kStand);
  CHECK(t.heard.size() == 3 && t.heard[2].number == kLand);

  // Again right after landing: a double jump. His new voice ends the old one.
  t.Forget();
  t.Run(0.1f, kJumps);
  while (!t.play.Get().onGround)
    t.Run(0.001f, kStand);
  t.Run(0.001f, kJumps);
  CHECK(t.play.Get().action == Vexx::Action::DoubleJump);
  CHECK(t.Count(5859) == 1 && t.Count(kJump) == 2 && t.Count(230) == 1 && t.heard.back().volume == 0.5f);
  CHECK(t.stopped.size() == 2 && t.stopped.back() == 2); // the first one was that of the jump before
}

static void TestLandings() {
  Try t(30);
  t.Run(4, kStand);
  CHECK(t.Count(kLand) == 1 && t.Count(5862) + t.Count(5864) == 1);
}

static void TestSliding() {
  Try t(1);
  t.Run(1, kStand);
  t.Run(1, kRun);
  t.Forget();
  VexxControls crouch = kRun;
  crouch.crouchHeld = true;
  t.Run(0.05f, crouch);
  CHECK(t.play.Get().action == Vexx::Action::CrouchedSkid && t.Count(kSlide) == 1 && t.Count(976) == 1 && t.stopped.empty());
  t.Run(2, crouch);
  CHECK(t.Count(kSlide) == 1 && t.stopped.size() == 1 && t.Count(kScuff) == 1);

  // It also stops if he starts again at the beginning.
  Try again(1);
  again.Run(1, kStand);
  again.Run(1, kRun);
  again.Run(0.05f, crouch);
  again.play.Restart();
  again.Forget();
  again.Run(0.02f, kStand);
  CHECK(again.stopped.size() == 1);
}

static void TestNumbers() {
  const Try t(1);
  const auto numbers = VexxSounds::Numbers(t.settings);
  for (const int number : {kStep, kJump, kLand, kSlide, 5862, 231})
    CHECK(std::find(numbers.begin(), numbers.end(), number) != numbers.end());
}

int main() {
  TestSteps();
  TestJumps();
  TestLandings();
  TestSliding();
  TestNumbers();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures == 0 ? 0 : 1;
}
