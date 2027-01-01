// Verifies frame-rate invariance across 30, 60, 120, and 240 FPS for Vexx movement/jumping/gliding,
// creature motion/gravity, level link timers/channels/platforms, and particle/trail motion.
#include "collision/solid_world.hpp"
#include "creatures/creatures.hpp"
#include "game/level_links.hpp"
#include "link_builder.hpp"
#include "particles/trail.hpp"
#include "player/play.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static SolidWorld MakeFlatFloor() {
  CollisionMesh mesh;
  mesh.corners = {{-200, 0, -200}, {-200, 0, 200}, {200, 0, 200}, {200, 0, -200}};
  mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 0}, {{0, 2, 3}, {0, 1, 0}, 0}};
  mesh.faceLists = {0, 1};
  mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  SolidWorld world;
  const std::size_t id = world.AddMesh(std::move(mesh));
  world.Place(id, kNoChange, 1.0f, 0);
  return world;
}

static void TestVexxFrameRates() {
  const VexxSettings settings;
  const SolidWorld world = MakeFlatFloor();
  constexpr int kRates[] = {30, 60, 120, 240};
  std::array<Vector, 4> endPositions{};
  std::array<float, 4> peakHeights{};

  for (std::size_t r = 0; r < 4; ++r) {
    const int fps = kRates[r];
    const float dt = 1.0f / static_cast<float>(fps);
    Play play({0, 1, 0}, 0, -50);
    float peakY = 0;
    for (int frame = 0; frame < fps * 2; ++frame) {
      const float t = static_cast<float>(frame) * dt;
      VexxControls ctrl;
      ctrl.forward = 1.0f;
      if (t >= 0.5f && t < 0.5f + dt * 1.5f)
        ctrl.jump = true;
      ctrl.jumpHeld = t >= 0.5f && t < 0.9f;
      play.Update(settings, world, ctrl, {}, dt);
      peakY = std::max(peakY, play.Get().position[1]);
    }
    endPositions[r] = play.Get().position;
    peakHeights[r] = peakY;
  }

  for (std::size_t r = 1; r < 4; ++r) {
    CHECK(std::fabs(endPositions[r][2] - endPositions[0][2]) < 0.25f);
    CHECK(std::fabs(endPositions[r][1] - endPositions[0][1]) < 0.05f);
    CHECK(std::fabs(peakHeights[r] - peakHeights[0]) < 0.2f);
  }
}

static void TestCreaturesFrameRates() {
  const SolidWorld world = MakeFlatFloor();
  constexpr int kRates[] = {30, 60, 120, 240};
  std::array<Vector, 4> positions{};
  for (std::size_t r = 0; r < 4; ++r) {
    const int fps = kRates[r];
    const float dt = 1.0f / static_cast<float>(fps);
    CreatureSettings settings;
    settings.species = Species::Podling;
    settings.radius = 0.5f;
    Creatures creatures(1);
    creatures.Add(settings, {0, 3, 0}, 0);
    const Prey prey{{0, 0, -8}, 0, true, true, false, false, false, false, 0};
    for (int frame = 0; frame < fps * 2; ++frame)
      creatures.Update(dt, world, &prey, [](std::size_t) { return true; });
    positions[r] = creatures.Get(0).position;
  }
  for (std::size_t r = 1; r < 4; ++r) {
    CHECK(std::fabs(positions[r][0] - positions[0][0]) < 0.35f);
    CHECK(std::fabs(positions[r][1] - positions[0][1]) < 0.1f);
    CHECK(std::fabs(positions[r][2] - positions[0][2]) < 0.35f);
  }
}

struct DummyOutput : LevelLinks::Output {
  int sounds = 0;
  void ShowChange(std::size_t) override {}
  void Move(std::size_t) override {}
  void Remove(std::size_t) override {}
  void SetMode(std::size_t, const LinkedLevel::Mode&) override {}
  void StartEffect(const EffectStart&) override {}
  void PlaySound(std::size_t, const LinkEvent&) override { ++sounds; }
};

static void TestLinksFrameRates() {
  constexpr int kRates[] = {30, 60, 120, 240};
  std::array<float, 4> finalX{};
  std::array<int, 4> finalSounds{};
  for (std::size_t r = 0; r < 4; ++r) {
    const int fps = kRates[r];
    const float dt = 1.0f / static_cast<float>(fps);
    LinkedLevel level;
    level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>();
    auto& obj = level.objects.emplace_back();
    obj.type = std::make_shared<LinkedLevel::Type>();
    obj.id = 1;
    obj.name = "mover";
    obj.links = ReadLinks(Group("actor", {
        LinkOf(Cause("Setup"), {
            Event("ChCh", {Value("tach", 1), Value("v", 10), Value("time", 2)}),
            Event("Start timer", {Value("ti", 1), Value("tm", 0.5), Value("rep", 1)}),
        }),
        LinkOf(Cause("Timer", {Value("ti", 1)}), {Event("Play sound", {})}),
    }));
    LevelLinks links(level);
    DummyOutput out;
    for (int frame = 0; frame < fps * 2; ++frame)
      links.Update(dt, nullptr, 0.5f, out);
    finalX[r] = links.Get(1).position[0];
    finalSounds[r] = out.sounds;
  }
  for (std::size_t r = 1; r < 4; ++r) {
    CHECK(std::fabs(finalX[r] - finalX[0]) < 0.1f);
    CHECK(std::abs(finalSounds[r] - finalSounds[0]) <= 1);
  }
}

static void TestTrailFrameRates() {
  constexpr int kRates[] = {30, 60, 120, 240};
  std::array<bool, 4> activeAtStart{};
  std::array<bool, 4> activeAfterEnd{};
  for (std::size_t r = 0; r < 4; ++r) {
    const int fps = kRates[r];
    const float dt = 1.0f / static_cast<float>(fps);
    TrailSettings s;
    s.partLifetime = 0.3f;
    s.partFadeOut = 0.2f;
    Chance chance(7);
    Trail trail(s, chance);
    float t = 0;
    for (int frame = 0; frame < fps; ++frame) {
      t += dt;
      Trail::Source src{{t * 5.0f, 0, 0}, 0, {1, 1, 1}, Vector{t * 5.0f, 1, 0}};
      trail.Update(dt, t < 0.5f ? &src : nullptr);
      if (frame == fps / 3)
        activeAtStart[r] = !trail.IsOver();
    }
    activeAfterEnd[r] = !trail.IsOver();
  }
  for (std::size_t r = 0; r < 4; ++r) {
    CHECK(activeAtStart[r]);
    CHECK(!activeAfterEnd[r]);
  }
}

// A small game drops him back in: until he lands, the stick and the buttons do nothing, he does not drift, and nothing hurts him.
static void TestDropIn() {
  const SolidWorld world = MakeFlatFloor();
  const VexxSettings settings;
  Play play({0, 1, 0}, 0, -50);
  VexxControls stick;
  stick.forward = 1;
  for (int i = 0; i < 30; ++i)
    play.Update(settings, world, {}, {}, 1 / 60.0f);
  play.SetSpeed({3, 0, 3});
  play.Put({0, 6, 0}, 0);
  play.DropIn();
  bool drifted = false, wasSafe = true;
  int frames = 0;
  for (; frames < 300 && play.DropsIn(); ++frames) {
    play.Update(settings, world, stick, {}, 1 / 60.0f);
    drifted = drifted || (play.DropsIn() && std::hypot(play.Get().position[0], play.Get().position[2]) > 0.01f);
    wasSafe = wasSafe && (!play.DropsIn() || !play.Get().CanBeHurt());
  }
  CHECK(frames > 10 && frames < 300 && !drifted && wasSafe);
  CHECK(play.Get().onGround && play.Get().CanBeHurt());
  for (int i = 0; i < 30; ++i)
    play.Update(settings, world, stick, {}, 1 / 60.0f);
  CHECK(std::hypot(play.Get().position[0], play.Get().position[2]) > 0.5f); // he walks again
}

int main() {
  TestDropIn();
  TestVexxFrameRates();
  TestCreaturesFrameRates();
  TestLinksFrameRates();
  TestTrailFrameRates();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
