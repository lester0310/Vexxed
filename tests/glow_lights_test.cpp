// Tests of the light from things that shine: which ones a character gets, and that they change softly.
#include "game/glow_lights.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace vexxed;
using Bytes = std::array<std::uint8_t, 3>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr float kFrame = 1 / 60.0f;

static Glow At(std::uint64_t key, float x, float reach = 10) { return {key, {x, 0, 0}, {{200, 100, 50}, {0, 30, 60}, 1, reach}}; }

static void TestEffects() {
  CHECK(FindEffectGlow("data\\particle\\glows\\latern_glow.eff") != nullptr);
  CHECK(FindEffectGlow("glows\\latern_glow.eff") != nullptr);
  CHECK(FindEffectGlow("data\\particle\\other_glows\\latern_glow.eff") == nullptr);
  CHECK(FindEffectGlow("data\\particle\\water\\bubble.eff") == nullptr);
  CHECK(FindEffectGlow("") == nullptr);
}

static void TestObjects() {
  CHECK(FindObjectGlow("data\\actors\\hub\\hubdoor_powered.atr") != nullptr);
  CHECK(FindObjectGlow("hubdoor_powered.atr") != nullptr);
  CHECK(FindObjectGlow("data\\actors\\hub\\hubdoor_dead.atr") == nullptr); // its dark twin
  CHECK(FindObjectGlow("data\\actors\\hub\\old_hubdoor_powered.atr") == nullptr);
  CHECK(FindEffectGlow("hubdoor_powered.atr") == nullptr);
}

// The light of an explosion goes out by itself. All others stay as they are.
static void TestAges() {
  GlowAges ages;
  const auto flash = [](std::uint64_t key) {
    Glow out = At(key, 0);
    out.look.lasts = 0.5f;
    return out;
  };
  float before = 2;
  int frames = 0;
  for (; frames < 60; ++frames) {
    std::vector<Glow> all = {At(1, 0), flash(2)};
    ages.Update(all, kFrame);
    CHECK(!all.empty() && all[0].key == 1 && all[0].look.strength == 1);
    if (all.size() < 2)
      break;
    CHECK(all[1].look.strength < before && (frames > 0 || all[1].look.strength == 1));
    before = all[1].look.strength;
  }
  CHECK(frames >= 29 && frames <= 31);
  // It stays out while its effect is still there, and a new one begins at full strength.
  std::vector<Glow> two = {flash(2), flash(3)};
  ages.Update(two, kFrame);
  CHECK(two.size() == 1 && two[0].key == 3 && two[0].look.strength == 1);
  // Forgotten once it was gone
  std::vector<Glow> none;
  ages.Update(none, kFrame);
  std::vector<Glow> again = {flash(2)};
  ages.Update(again, kFrame);
  CHECK(again.size() == 1 && again[0].look.strength == 1);
}

static void TestNothing() {
  GlowOn on;
  const auto nothing = on.Update({}, {}, kFrame);
  CHECK(nothing.count == 0 && nothing.tint == (Bytes{255, 255, 255}));
  const std::vector<Glow> far = {At(1, 11)};
  CHECK(on.Update(far, {}, kFrame).count == 0);
}

static void TestSoft() {
  GlowOn on;
  const std::vector<Glow> one = {At(1, 0)};
  int before = 0, frames = 0;
  for (; frames < 60 && before < 200; ++frames) {
    const auto now = on.Update(one, {}, kFrame);
    const int red = now.count > 0 ? now.lights[0].color[0] : 0;
    CHECK(red >= before && red - before <= 18);
    before = red;
  }
  CHECK(frames >= 11 && frames <= 13); // 0.2 seconds
  CHECK((on.Update(one, {}, kFrame).tint == Bytes{255, 225, 195}));
  // It is gone: it goes out where it was.
  const auto going = on.Update({}, {}, kFrame);
  CHECK(going.count == 1 && going.lights[0].color[0] < 200 && going.lights[0].color[0] > 150);
  for (int i = 0; i < 12; ++i)
    on.Update({}, {}, kFrame);
  CHECK(on.Update({}, {}, kFrame).count == 0);
  // After a jump in time at once
  CHECK(on.Update(one, {}, 5).lights[0].color[0] == 200);
  CHECK(on.Update({}, {}, -1).count == 0);
}

// What changes softly by itself, as the lava does, comes through unchanged from the first frame on.
static void TestUnchanged() {
  GlowOn on;
  Glow lava{1, {1, 2, 3}, {{255, 130, 30}, {0, 36, 80}, 0.37f}, true};
  for (const float strength : {0.37f, 0.9f, 0.02f, 1.0f}) {
    lava.look.strength = strength;
    const auto now = on.Update({&lava, 1}, {50, 0, 0}, kFrame);
    CHECK(now.count == 1 && now.lights[0].position == lava.position && now.lights[0].fade == 0 && now.levelLight == 1);
    CHECK((now.lights[0].color == Bytes{static_cast<std::uint8_t>(255 * strength), static_cast<std::uint8_t>(130 * strength), static_cast<std::uint8_t>(30 * strength)}));
    CHECK((now.tint == Bytes{255, static_cast<std::uint8_t>(255 - 36 * strength), static_cast<std::uint8_t>(255 - 80 * strength)}));
  }
}

// What needs room takes it from the level's light, but never all of it.
static void TestRoom() {
  GlowOn on;
  std::vector<Glow> all = {At(1, 0), At(2, 0), At(3, 0)};
  CHECK(on.Update(all, {}, 5).levelLight == 1);
  all[0].look.room = 0.5f;
  CHECK(on.Update(all, {}, 5).levelLight == 0.5f);
  all[1].look.room = all[2].look.room = 0.5f;
  const float left = on.Update(all, {}, 5).levelLight;
  CHECK(left > 0.3f && left < 0.5f);
}

static void TestStrongest() {
  GlowOn on;
  std::vector<Glow> all = {At(1, 8), At(2, 1), At(3, 6), At(4, 2), At(5, 3)};
  const auto now = on.Update(all, {}, 5);
  CHECK(now.count == 3);
  float sum = 0;
  for (const auto& light : now.lights)
    sum += light.position[0];
  CHECK(sum == 6); // 1, 2 and 3
  CHECK(now.lights[0].color[0] > now.lights[1].color[0] && now.lights[1].color[0] > now.lights[2].color[0]);

  // He walks past a row of torches: no light changes by more than it may in one frame.
  GlowOn walks;
  std::vector<Glow> row;
  for (int i = 0; i < 10; ++i)
    row.push_back(At(static_cast<std::uint64_t>(i), static_cast<float>(i) * 2));
  walks.Update(row, {0, 1, 0}, 5);
  const auto lightOf = [](const CharacterGlow& glow, float x) {
    for (std::size_t i = 0; i < glow.count; ++i)
      if (glow.lights[i].position[0] == x)
        return static_cast<int>(glow.lights[i].color[0]);
    return 0;
  };
  auto last = walks.Update(row, {0, 1, 0}, kFrame);
  for (float x = 0; x < 18; x += 0.1f) {
    const auto next = walks.Update(row, {x, 1, 0}, kFrame);
    for (const Glow& torch : row)
      CHECK(std::abs(lightOf(next, torch.position[0]) - lightOf(last, torch.position[0])) <= 18);
    last = next;
  }
  CHECK(last.count == 3);
}

int main() {
  TestEffects();
  TestObjects();
  TestAges();
  TestNothing();
  TestSoft();
  TestUnchanged();
  TestRoom();
  TestStrongest();
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
