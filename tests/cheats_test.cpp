// Tests for God Mode and Fly Mode cheats on Vexx.
#include "collision/solid_world.hpp"
#include "game/cheats.hpp"
#include "menu/disc_page.hpp"
#include "menu/page_words.hpp"
#include "menu/port_pages.hpp"
#include "player/vexx.hpp"
#include "video/flying_camera.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestGodMode() {
  VexxSettings settings;
  Vexx vexx;
  vexx.position = {0, 5, 0};
  vexx.health = Vexx::kMostHealth;
  vexx.isInvincible = true;

  CHECK(!vexx.CanBeHurt());
  vexx.Hurt(settings, {1, 5, 0}, 3);
  CHECK(vexx.health == Vexx::kMostHealth && !vexx.IsDying());

  CHECK(!vexx.SeemsHurt()); // creatures do not know, and go on attacking
  for (const HarmKind kind : {HarmKind::Usual, HarmKind::Frozen, HarmKind::Drowned, HarmKind::Lava, HarmKind::Fire, HarmKind::Shock})
    CHECK(!vexx.Harm(settings, {0, 5, 0}, 10, kind, [] { return 0.5f; }));
  CHECK(vexx.health == Vexx::kMostHealth && !vexx.IsDying());
  // HandleDamage lets these through
  for (const HarmKind kind : {HarmKind::Squashed, HarmKind::Crushed, HarmKind::Quicksand, HarmKind::Fall, HarmKind::OtherFall}) {
    Vexx other;
    other.health = Vexx::kMostHealth;
    other.isInvincible = true;
    CHECK(other.Harm(settings, {0, 5, 0}, 10, kind, [] { return 0.5f; }) && other.health <= 0);
  }

  // Turning off restores normal damage
  vexx.isInvincible = false;
  CHECK(vexx.CanBeHurt());
  vexx.Hurt(settings, {1, 5, 0}, 2);
  CHECK(vexx.health == Vexx::kMostHealth - 2);
}

static void TestFlyMode() {
  VexxSettings settings;
  SolidWorld world;
  Vexx vexx;
  vexx.position = {0, 2, 0};
  vexx.SetFlying(true);
  CHECK(vexx.IsFlying() && !vexx.onGround);
  CHECK(!vexx.CanBeHurt());

  VexxControls controls;
  controls.forward = 1;
  controls.flyUp = 1;
  const Vector start = vexx.position;
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 0);
  // A second: 15 m forward (-z) and 10 up, no gravity
  CHECK(std::fabs(vexx.position[2] - (start[2] - 15.0f)) < 0.01f);
  CHECK(std::fabs(vexx.position[1] - (start[1] + 10.0f)) < 0.01f);

  // Fast mode = 4x speed
  controls.flyFast = true;
  controls.flyUp = 0;
  const float beforeZ = vexx.position[2];
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 0);
  CHECK(std::fabs(vexx.position[2] - (beforeZ - 60.0f)) < 0.1f);

  // Along the axes of the world: forward is +z, wherever the camera looks. A stick that is pushed a little does nothing.
  controls.flyFast = false;
  controls.flyByAxes = true;
  const float beforeAxes = vexx.position[2];
  for (int i = 0; i < 60; ++i)
    vexx.Step(settings, world, controls, 1);
  CHECK(std::fabs(vexx.position[2] - (beforeAxes + 15.0f)) < 0.1f && vexx.yaw == 0);
  controls.flyByAxes = false;
  controls.forward = 0.4f;
  vexx.Step(settings, world, controls, 0);
  CHECK(vexx.velocity[2] == 0);

  vexx.SetFlying(false);
  CHECK(!vexx.IsFlying() && vexx.action == Vexx::Action::Fall);
}

static void TestLevelSelectStartsHere() {
  Cheats cheats;
  cheats.currentLevel = "data\\levels\\world1\\split\\ac3\\ac3.atr";
  const CheatsPage page(cheats, FindPlayableLevels({"data\\levels\\world1\\split\\ac1\\ac1.atr", cheats.currentLevel}));
  CHECK(page.ValueOf(CheatsRow::LevelSelect, 0) == "world1/ac3");
}

static void TestLevelSelect() {
  const auto levels = FindPlayableLevels({
      "data\\levels\\frontend\\memorycard\\mainmenu\\mainmenu.atr",
      "data\\levels\\huds\\gameover\\gameover.atr",
      "data\\levels\\world1\\split\\ac1\\ac1.atr",
      "data\\levels\\world4\\gate_beta\\gate_beta.atr",
      "data\\levels\\world2\\final\\dragonsreach\\dragonsreach.atr",
  });
  CHECK(levels.size() == 3);
  CHECK(levels[0].label == "Hall of Heroes");
  CHECK(levels[1].label == "world1/ac1" && levels[2].label == "world2/dragonsreach");

  Cheats cheats;
  CheatsPage page(cheats, levels);
  // Navigate down to LevelSelect (index 4)
  for (int i = 0; i < 4; ++i)
    page.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  CHECK(page.Focus() == CheatsRow::LevelSelect);
  CHECK(page.ValueOf(CheatsRow::LevelSelect, 2) == "Hall of Heroes");
  // Step right to world1/ac1 and press A to warp and close
  page.Update(0.016f, {MenuButton::kRight, 0, MenuButton::kRight});
  CHECK(page.ValueOf(CheatsRow::LevelSelect, 2) == "world1/ac1");
  const auto happened = page.Update(0.016f, {MenuButton::kA, 0, MenuButton::kA});
  CHECK(happened.changed && happened.closed);
  CHECK(cheats.warpLevel == "data\\levels\\world1\\split\\ac1\\ac1.atr");
  // Every cheat warns, in every language; turning them all off does not.
  for (int language = 0; language < 5; ++language) {
    const std::string warning = CheatsWarning(language);
    CHECK(!warning.empty() && warning.find('&') == std::string::npos);
    for (const CheatsRow row : {CheatsRow::GodMode, CheatsRow::FlyMode, CheatsRow::BrainDead, CheatsRow::InfinitePower, CheatsRow::LevelSelect})
      CHECK(ExplanationOf(row, language).ends_with(warning));
    CHECK(ExplanationOf(CheatsRow::DisableAll, language).find(warning) == std::string::npos);
  }
}

// The texts name the keys, or the buttons while a controller is connected, and never both.
static void TestTextsNameTheDevice() {
  constexpr KeyCode kFly = KeyCode::T;
  for (const int language : {2, 3, 4, 6, 7}) {
    const std::string byKey = NameOf(CheatsRow::FlyMode, language, kFly), howByKey = ExplanationOf(CheatsRow::FlyMode, language, kFly);
    const std::string levelByKey = ExplanationOf(CheatsRow::LevelSelect, language), discByKey = DiscExplanation(language);
    CHECK(byKey.ends_with("(T)") && howByKey.find("L+R") == std::string::npos && howByKey.find(" T") != std::string::npos);
    CHECK(levelByKey.find(AcceptName(language)) != std::string::npos && discByKey.find(AcceptName(language)) != std::string::npos && AcceptName(language) != "A");
    isControllerConnected = true;
    CHECK(NameOf(CheatsRow::FlyMode, language, kFly).ends_with("(L+R)") && ExplanationOf(CheatsRow::FlyMode, language, kFly).find("L+R") != std::string::npos);
    CHECK(AcceptName(language) == "A" && BackName(language) == "B" && ExplanationOf(CheatsRow::LevelSelect, language) != levelByKey && DiscExplanation(language) != discByKey);
    isControllerConnected = false;
    usesTouch = true; // no key and no button is named
    CHECK(NameOf(CheatsRow::FlyMode, language, kFly).find('(') == std::string::npos);
    usesTouch = false;
    CHECK(NameOf(CheatsRow::FlyMode, language, kFly) == byKey);
  }
  CHECK(NameOf(CheatsRow::FlyMode, 2) == "Fly mode (N)" && CancelKeyNote(2) == "Escape cancels.");
}

int main() {
  TestGodMode();
  TestFlyMode();
  TestLevelSelect();
  TestTextsNameTheDevice();
  TestLevelSelectStartsHere();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
