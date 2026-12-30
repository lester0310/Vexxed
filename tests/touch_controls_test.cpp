// Tests of the buttons and the stick for fingers.
#include "input/touch_controls.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

using Mode = TouchControls::Mode;
using Use = TouchControls::Use;

static TouchControls Make(Mode mode = Mode::Play) { // a phone with a camera at the left
  TouchControls touch;
  touch.SetArea({-200, 0, 840, 480}, {-160, 0, 840, 480});
  touch.SetMode(mode);
  touch.Show();
  return touch;
}
static CameraControls Read(TouchControls& touch, const ControlSettings& settings = {}) {
  CameraControls out;
  touch.AddTo(out, settings);
  return out;
}
static TouchControls::Place PlaceOf(const TouchControls& touch, TouchButton button) {
  for (const auto& place : touch.Places())
    if (place.button == button)
      return place;
  CHECK(false);
  return {};
}
static void Press(TouchControls& touch, std::uint64_t finger, TouchButton button) {
  const auto place = PlaceOf(touch, button);
  touch.Down(finger, place.x, place.y);
}
static bool IsNear(float a, float b) { return std::abs(a - b) < 0.01f; }

static void TestStick() {
  TouchControls touch = Make();
  CHECK(touch.GetStick() && !touch.GetStick()->isHeld);
  touch.Down(1, 0, 300); // it begins wherever the thumb comes down
  CHECK(!Read(touch).IsActive() && touch.GetStick()->x == 0 && touch.GetStick()->isHeld);
  touch.Move(1, 4, 300);
  CHECK(!Read(touch).IsActive()); // the thumb shakes
  touch.Move(1, 500, 300);
  CHECK(IsNear(Read(touch).right, 1) && IsNear(touch.GetStick()->thumbX, TouchControls::kStickRadius));
  touch.Move(1, 0, 300 - TouchControls::kStickRadius / 2);
  const auto half = Read(touch);
  CHECK(half.right == 0 && half.forward > 0.3f && half.forward < 0.5f);
  touch.Move(1, 100, 400);
  const auto both = Read(touch);
  CHECK(IsNear(std::hypot(both.right, both.forward), 1) && both.forward < 0); // not faster to a corner
  touch.Up(1);
  CHECK(!Read(touch).IsActive());
}

static void TestTogether() {
  TouchControls touch = Make();
  touch.Down(1, 0, 300);
  touch.Move(1, 0, 200);
  touch.Down(2, 500, 200);
  touch.Move(2, 600, 180);
  Press(touch, 3, TouchButton::Jump);
  auto now = Read(touch);
  CHECK(IsNear(now.forward, 1) && IsNear(now.degreesRight, 30) && IsNear(now.degreesUp, 6) && now.jump && now.jumpHeld && !now.attack);
  now = Read(touch);
  CHECK(IsNear(now.forward, 1) && now.degreesRight == 0 && !now.jump && now.jumpHeld);
  touch.Up(3);
  CHECK(!Read(touch).jumpHeld);
  ControlSettings other;
  other.cameraSensitivity = 200;
  other.invertCameraX = true;
  touch.Move(2, 610, 180);
  CHECK(IsNear(Read(touch, other).degreesRight, -6));
  touch.Down(4, 500, 300); // a second finger does not take the camera away from the first
  touch.Move(4, 400, 300);
  CHECK(Read(touch).degreesRight == 0);
}

static void TestButtons() {
  TouchControls touch = Make();
  Press(touch, 1, TouchButton::Attack);
  touch.Up(1); // before the next frame
  auto now = Read(touch);
  CHECK(now.attack && now.attackHeld && (now.menu & MenuButton::kB) != 0);
  CHECK(!Read(touch).attackHeld);
  Press(touch, 1, TouchButton::Crouch);
  CHECK(Read(touch).crouchHeld && !Read(touch).flyToggle);
  Press(touch, 2, TouchButton::Claws);
  now = Read(touch);
  CHECK(now.claws && now.goBehind && now.swim == 1 && now.flyToggle && !Read(touch).flyToggle);
  touch.LetGo();
  Press(touch, 1, TouchButton::Pause);
  CHECK((Read(touch).menu & MenuButton::kStart) != 0);
  for (const Mode mode : {Mode::Play, Mode::Menu, Mode::Page}) { // all inside, and not over each other
    touch.SetMode(mode);
    for (const auto& a : touch.Places()) {
      CHECK(a.x - a.radius >= -160 && a.x + a.radius <= 840 && a.y - a.radius >= 0 && a.y + a.radius <= 480);
      for (const auto& b : touch.Places())
        CHECK(a.button == b.button || std::hypot(a.x - b.x, a.y - b.y) > a.radius + b.radius);
    }
  }
}

static void TestMenus() {
  TouchControls touch = Make();
  Press(touch, 1, TouchButton::Pause);
  Read(touch);
  touch.SetMode(Mode::Menu);
  CHECK(Read(touch).menu == 0 && !touch.GetStick()); // the finger is still there, and does nothing in the menu
  touch.Move(1, 0, 0);
  touch.Up(1);
  Press(touch, 1, TouchButton::Up);
  CHECK((Read(touch).menu & (MenuButton::kUp | MenuButton::kAny)) == (MenuButton::kUp | MenuButton::kAny));
  const auto right = PlaceOf(touch, TouchButton::Right);
  touch.Move(1, right.x, right.y);
  CHECK((Read(touch).menu & (MenuButton::kUp | MenuButton::kRight)) == MenuButton::kRight);
  touch.Up(1);
  touch.Down(1, 320, 200);
  touch.Move(1, 100, 200);
  CHECK(!Read(touch).IsActive());
  Press(touch, 2, TouchButton::A);
  const auto now = Read(touch);
  CHECK((now.menu & MenuButton::kA) != 0 && (now.menu & MenuButton::kStart) != 0 && now.confirm && !now.jump);
}

static void TestHiding() {
  TouchControls touch = Make();
  Press(touch, 1, TouchButton::Jump);
  touch.Hide();
  CHECK(!touch.IsShown() && !Read(touch).jumpHeld);
  touch.Up(1);
  Press(touch, 1, TouchButton::Jump); // this one only brings them back
  CHECK(touch.IsShown() && !Read(touch).jump);
  touch.Up(1);
  Press(touch, 1, TouchButton::Jump);
  CHECK(Read(touch).jump);
  touch.SetUse(Use::Never);
  CHECK(!touch.IsShown());
  touch.LetGo();
  Press(touch, 1, TouchButton::Jump);
  CHECK(!Read(touch).jump);
  touch.SetUse(Use::Always);
  touch.Hide();
  CHECK(touch.IsShown());
}

static void TestMenuFinger() {
  TouchControls touch = Make(Mode::Menu);
  touch.Hide();
  touch.Down(1, 320, 200); // the entries are there, also while the buttons are not
  touch.Up(1);
  const auto tap = touch.TakeFinger();
  CHECK(tap && tap->begins && tap->ends && tap->x == 320 && !touch.TakeFinger());
  Press(touch, 1, TouchButton::A);
  CHECK(!touch.TakeFinger()); // on a button
  touch.Down(2, 320, 200);
  CHECK(touch.TakeFinger()->begins);
  touch.Down(3, 100, 100); // only one finger counts
  touch.Move(2, 330, 210);
  CHECK(!touch.TakeFinger()->begins && touch.TakeFinger()->x == 330 && touch.TakeFinger()->startX == 320);
  touch.Cancel(2);
  CHECK(!touch.TakeFinger());
  touch.LetGo();
  touch.Down(4, 320, 200);
  touch.SetMode(Mode::Page); // it was meant for the other menu
  CHECK(!touch.TakeFinger());
  touch.SetMode(Mode::Play);
  touch.Down(5, 320, 200);
  CHECK(!touch.TakeFinger());
}

int main() {
  TestMenuFinger();
  TestStick();
  TestTogether();
  TestButtons();
  TestMenus();
  TestHiding();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
