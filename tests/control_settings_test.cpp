// Tests of ControlSettings serialization and stick deadzone rescaling.
#include "menu/control_settings.hpp"
#include "menu/port_pages.hpp"
#include "menu/settings.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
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
  custom.mouseSensitivity = 70;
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
  // "1" is a key and a number: the name of the setting decides.
  const ControlSettings digits = ControlSettings::Parse("key-jump 1\ninvert-camera-x 1\n");
  CHECK(digits.keyJump == ParseKeyCode("1") && digits.invertCameraX);
  CHECK(KeyNumber(KeyCode::Space) == 44 && KeyOfNumber(-3) == KeyCode::MouseRight && IsKeptByTheGame(26) && !IsKeptByTheGame(44));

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

// A file from before the mouse had its own values: nobody's camera changes.
static void TestOldFile() {
  const ControlSettings old = ControlSettings::Parse("camera-sensitivity 150\ninvert-camera-x 0\ninvert-camera-y 1\n");
  CHECK(old.cameraSensitivity == 150 && old.mouseSensitivity == 150 && !old.invertMouseX && old.invertCameraY && old.invertMouseY);
  // Each new name counts for itself, wherever it stands, and a wrong value is none.
  const ControlSettings mixed = ControlSettings::Parse("mouse-sensitivity 80\ncamera-sensitivity 150\ninvert-camera-x 1\ninvert-mouse-x 0\ninvert-camera-y 1\n");
  CHECK(mixed.mouseSensitivity == 80 && mixed.cameraSensitivity == 150 && mixed.invertCameraX && !mixed.invertMouseX && mixed.invertMouseY);
  CHECK(ControlSettings::Parse("camera-sensitivity 150\nmouse-sensitivity 999\n").mouseSensitivity == 150);
  // It is written with the new names, and stays the same from then on.
  CHECK(old.ToText().find("mouse-sensitivity 150\n") != std::string::npos && ControlSettings::Parse(old.ToText()) == old);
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
  const auto press = [&](std::uint32_t button) { return page.Update(0.016f, {button, 0, button}); };
  // One row for the camera is for the stick and the mouse.
  CHECK(press(MenuButton::kRight).changed && settings.cameraSensitivity == 110 && settings.mouseSensitivity == 110);
  for (int i = 0; i < 6; ++i)
    press(MenuButton::kDown);
  CHECK(page.Focus() == ControlsRow::KeyJump && page.ValueOf(ControlsRow::KeyJump, 2) == "Space");
  // Left and right do nothing on a key; A asks for the new one.
  CHECK(!press(MenuButton::kRight).changed && settings.keyJump == KeyCode::Space && !page.CanStep(ControlsRow::KeyJump, 1));
  press(MenuButton::kA);
  CHECK(page.IsWaitingForKey());
  press(MenuButton::kDown);
  CHECK(page.Focus() == ControlsRow::KeyJump);
  keyCapture.pressed = ParseKeyCode("H");
  CHECK(press(0).changed && !page.IsWaitingForKey() && page.ValueOf(ControlsRow::KeyJump, 2) == "H");
  // The key of another action: they swap.
  press(MenuButton::kA);
  keyCapture.pressed = KeyCode::E;
  press(0);
  CHECK(settings.keyJump == KeyCode::E && settings.keyAttack == ParseKeyCode("H"));
  // B and Escape leave the key as it was.
  press(MenuButton::kA);
  CHECK(!press(MenuButton::kB).closed && !page.IsWaitingForKey() && settings.keyJump == KeyCode::E);
  press(MenuButton::kA);
  keyCapture.isCancelled = true;
  press(0);
  CHECK(!page.IsWaitingForKey() && settings.keyJump == KeyCode::E);
  // The buttons for fingers have a row only where there is a touchscreen.
  CHECK(std::find(page.Rows().begin(), page.Rows().end(), ControlsRow::Touch) == page.Rows().end());
  hasTouchscreen = true;
  ControlsPage onPhone(settings);
  hasTouchscreen = false;
  for (int i = 0; i < 6; ++i)
    onPhone.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  CHECK(onPhone.Focus() == ControlsRow::Touch && onPhone.ValueOf(ControlsRow::Touch, 2) == "Automatic" && NameOf(ControlsRow::Touch, 2) == "Touch buttons");
  CHECK(NameOf(ControlsRow::KeyJump, 2) == "Jump key" && onPhone.Update(0.016f, {MenuButton::kRight, 0, MenuButton::kRight}).changed && settings.touchButtons == 1);
  CHECK(ControlSettings::Parse(settings.ToText()).touchButtons == 1);
  // Only the Android app has rows for the size, the opacity and the vibration of its own buttons.
  CHECK(std::find(onPhone.Rows().begin(), onPhone.Rows().end(), ControlsRow::TouchSize) == onPhone.Rows().end());
  hasTouchscreen = hasPhoneButtons = true;
  ControlsPage inApp(settings);
  hasTouchscreen = hasPhoneButtons = false;
  for (int i = 0; i < 7; ++i)
    inApp.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  CHECK(inApp.Focus() == ControlsRow::TouchSize && inApp.ValueOf(ControlsRow::TouchSize, 2) == "100%" && NameOf(ControlsRow::TouchSize, 2) == "Touch button size");
  CHECK(inApp.Update(0.016f, {MenuButton::kRight, 0, MenuButton::kRight}).changed && settings.touchSize == 110);
  inApp.Update(0.016f, {0, 0, 0});
  inApp.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  CHECK(inApp.Focus() == ControlsRow::TouchOpacity && inApp.ValueOf(ControlsRow::TouchOpacity, 2) == "100%" && !inApp.CanStep(ControlsRow::TouchOpacity, 1));
  inApp.Update(0.016f, {0, 0, 0});
  CHECK(inApp.Update(0.016f, {MenuButton::kLeft, 0, MenuButton::kLeft}).changed && settings.touchOpacity == 90);
  inApp.Update(0.016f, {0, 0, 0});
  inApp.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  CHECK(inApp.Focus() == ControlsRow::TouchVibration && NameOf(ControlsRow::TouchVibration, 2) == "Touch vibration" && NameOf(ControlsRow::KeyJump, 2) == "Jump key");
  const ControlSettings kept = ControlSettings::Parse(settings.ToText());
  CHECK(kept.touchSize == 110 && kept.touchOpacity == 90 && kept.touchVibration);
  CHECK(ControlSettings::Parse("touch-size 500\ntouch-opacity 5\n").touchSize == 100 && ControlSettings::Parse("touch-opacity 5\n").touchOpacity == 100);
  // A phone has no keys to choose, and rows for controllers only while there is one.
  isOnComputer = false;
  const auto has = [](const ControlsPage& shown, ControlsRow row) { return std::find(shown.Rows().begin(), shown.Rows().end(), row) != shown.Rows().end(); };
  const ControlsPage alone(settings);
  CHECK(has(alone, ControlsRow::Sensitivity) && has(alone, ControlsRow::InvertY) && has(alone, ControlsRow::Defaults));
  CHECK(!has(alone, ControlsRow::KeyJump) && !has(alone, ControlsRow::KeyFly) && !has(alone, ControlsRow::Rumble) && !has(alone, ControlsRow::Layout));
  isControllerConnected = true;
  const ControlsPage withController(settings);
  CHECK(has(withController, ControlsRow::Rumble) && has(withController, ControlsRow::Deadzone) && !has(withController, ControlsRow::KeyJump));
  isControllerConnected = false;
  isOnComputer = true;
  // Move to Defaults (last row) and restore
  while (page.Focus() != ControlsRow::Defaults)
    page.Update(0.016f, {MenuButton::kDown, 0, MenuButton::kDown});
  const auto reset = page.Update(0.016f, {MenuButton::kA, 0, MenuButton::kA});
  CHECK(reset.changed && settings == ControlSettings());
}

int main() {
  TestParseAndSerialize();
  TestOldFile();
  TestDeadzone();
  TestControlsPageKeyRemapping();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
