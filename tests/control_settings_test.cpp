// Tests of ControlSettings serialization and stick deadzone rescaling.
#include "menu/control_settings.hpp"
#include "menu/port_pages.hpp"
#include "menu/settings.hpp"
#include "video/flying_camera.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static void TestParseAndSerialize() {
  const ControlSettings usual;
  CHECK(ControlSettings::Parse("") == usual && ControlSettings::Parse(usual.ToText()) == usual);

  ControlSettings custom;
  custom.cameraSensitivity = 160;
  custom.invertCameraX = true;
  custom.invertCameraY = true;
  custom.stickDeadzone = 25;
  custom.controllerRumble = false;
  custom.controllerLayout = 1;
  custom.keyJump = KeyCode::MouseRight;
  custom.keyAttack = KeyCode::MouseLeft;
  custom.keyCrouch = KeyCode::LCtrl;
  custom.keyFly = KeyCode::T;
  CHECK(ControlSettings::Parse(custom.ToText()) == custom);
  CHECK(KeyName(KeyCode::MouseLeft) == "MouseLeft" && ParseKeyCode("MouseLeft") == KeyCode::MouseLeft);
  CHECK(!ParseKeyCode("NotAKey").has_value());

  // Invalid values stay at default; valid ones apply.
  const ControlSettings partial = ControlSettings::Parse(
      "camera-sensitivity 999\nstick-deadzone 2\ncontroller-layout 4\ninvert-camera-y 1\ncontroller-rumble 0\r\nunknown 123\n");
  CHECK(partial.cameraSensitivity == usual.cameraSensitivity);
  CHECK(partial.stickDeadzone == usual.stickDeadzone);
  CHECK(partial.controllerLayout == usual.controllerLayout);
  CHECK(partial.invertCameraY);
  CHECK(!partial.controllerRumble);

  // Round-trip through full Settings
  Settings full;
  full.language = 6;
  full.graphics.bloom = 2;
  full.controls = custom;
  CHECK(Settings::Parse(full.Write()) == full);
}

static void TestDeadzone() {
  CHECK(Near(RescaleStickAxis(0.0f, 56.0f, 15), 0.0f));
  CHECK(Near(RescaleStickAxis(8.0f, 56.0f, 15), 0.0f));    // 8/56 = 0.142 < 0.15
  CHECK(Near(RescaleStickAxis(-8.0f, 56.0f, 15), 0.0f));
  CHECK(Near(RescaleStickAxis(56.0f, 56.0f, 15), 1.0f));
  CHECK(Near(RescaleStickAxis(-56.0f, 56.0f, 15), -1.0f));
  CHECK(Near(RescaleStickAxis(100.0f, 56.0f, 15), 1.0f));  // clamped
  const float mid = RescaleStickAxis(32.2f, 56.0f, 15);    // ~0.575 normalized -> (0.575-0.15)/0.85 = 0.5
  CHECK(Near(mid, 0.5f));
  CHECK(Near(RescaleStickAxis(10.0f, 0.0f, 15), 0.0f));
}

static void TestControlsPageKeyRemapping() {
  ControlSettings settings;
  ControlsPage page(settings);
  // Move down to KeyJump (index 6) and cycle to next key (E)
  for (int i = 0; i < 6; ++i)
    page.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  CHECK(page.Focus() == ControlsRow::KeyJump);
  CHECK(page.ValueOf(ControlsRow::KeyJump, 2) == "Space");
  const auto stepped = page.Update(0.016f, {MenuButton::kRight, 0, MenuButton::kRight});
  CHECK(stepped.changed && settings.keyJump == KeyCode::E && page.ValueOf(ControlsRow::KeyJump, 2) == "E");
  // Move to Defaults (last row) and restore
  while (page.Focus() != ControlsRow::Defaults)
    page.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  const auto reset = page.Update(0.016f, {MenuButton::kA, 0, MenuButton::kA});
  CHECK(reset.changed && settings == ControlSettings());
}

int main() {
  TestParseAndSerialize();
  TestDeadzone();
  TestControlsPageKeyRemapping();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
