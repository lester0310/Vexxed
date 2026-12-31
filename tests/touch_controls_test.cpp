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

using Style = TouchControls::Style;

// A phone with a camera at the left. Classic is the style of a computer with a touchscreen.
static TouchControls Make(Mode mode = Mode::Play, Style style = Style::Classic) {
  TouchControls touch;
  touch.SetStyle(style);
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
  CHECK(now.claws && now.goBehind && now.swim == 1 && !now.flyToggle);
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

static TouchHints InAir() {
  TouchHints hints;
  hints.hasVexx = true;
  return hints;
}
static TouchHints OnGround() {
  TouchHints hints = InAir();
  hints.canFlick = true;
  return hints;
}

// From Crouch towards Jump or Attack: the moves that need two buttons at once on a controller
static void TestFlick() {
  TouchControls touch = Make(Mode::Play, Style::Phone);
  touch.SetHints(OnGround());
  const auto crouch = PlaceOf(touch, TouchButton::Crouch), jump = PlaceOf(touch, TouchButton::Jump), attack = PlaceOf(touch, TouchButton::Attack);
  const float upX = (jump.x - crouch.x) / std::hypot(jump.x - crouch.x, jump.y - crouch.y), upY = (jump.y - crouch.y) / std::hypot(jump.x - crouch.x, jump.y - crouch.y);
  const float way = std::hypot(jump.x - crouch.x, jump.y - crouch.y);

  touch.Down(1, crouch.x, crouch.y);
  auto now = Read(touch);
  CHECK(now.crouchHeld && !now.jump); // Crouch counts at once
  touch.Move(1, crouch.x + upX * way * 0.3f, crouch.y + upY * way * 0.3f);
  CHECK(touch.GetFlick() && touch.GetFlick()->aim == TouchButton::Jump && touch.GetFlick()->done < 1 && touch.Flicks() == 0);
  CHECK(!Read(touch).jump);
  touch.Move(1, crouch.x + upX * way * 0.5f, crouch.y + upY * way * 0.5f); // during the move, long before the finger reaches Jump
  CHECK(touch.Flicks() == 1 && touch.LastFlick() == TouchButton::Jump && !touch.GetFlick());
  now = Read(touch);
  CHECK(now.jump && now.jumpHeld && now.crouchHeld); // the game sees both together
  now = Read(touch);
  CHECK(!now.jump && now.jumpHeld && now.crouchHeld);
  now = Read(touch);
  CHECK(now.jumpHeld && !now.crouchHeld); // then the finger is on Jump alone, and holds it
  touch.Move(1, attack.x, attack.y);      // once for each touch
  CHECK(touch.Flicks() == 1 && !Read(touch).attack && Read(touch).jumpHeld);
  touch.Up(1);
  CHECK(!Read(touch).jumpHeld);

  // The way counts from where the finger came down: on the upper edge of Crouch, without moving, it is no flick.
  touch.Down(1, crouch.x + upX * crouch.radius, crouch.y + upY * crouch.radius);
  touch.Move(1, crouch.x + upX * crouch.radius + 2, crouch.y + upY * crouch.radius - 2);
  CHECK(touch.Flicks() == 1 && Read(touch).crouchHeld);
  touch.Up(1);

  const float toX = (attack.x - crouch.x) / std::hypot(attack.x - crouch.x, attack.y - crouch.y), toY = (attack.y - crouch.y) / std::hypot(attack.x - crouch.x, attack.y - crouch.y);
  touch.Down(1, crouch.x, crouch.y);
  Read(touch);
  touch.Move(1, crouch.x + toX * 60, crouch.y + toY * 60);
  now = Read(touch);
  CHECK(touch.Flicks() == 2 && touch.LastFlick() == TouchButton::Attack && now.attack && now.attackHeld && now.crouchHeld && !now.jump);
  touch.Up(1);
  Read(touch), Read(touch);

  // Between the two it is neither, and away from both it is nothing. Crouch stays held.
  const float midX = upX + toX, midY = upY + toY, mid = std::hypot(midX, midY);
  for (const auto& [dx, dy] : {std::pair{midX / mid, midY / mid}, std::pair{1.0f, 0.0f}, std::pair{0.0f, 1.0f}, std::pair{-0.5f, 1.0f}}) {
    touch.Down(1, crouch.x, crouch.y);
    touch.Move(1, crouch.x + dx * 30, crouch.y + dy * 30);
    CHECK(touch.GetFlick() && !touch.GetFlick()->aim);
    touch.Move(1, crouch.x + dx * 90, crouch.y + dy * 90);
    now = Read(touch);
    CHECK(touch.Flicks() == 2 && now.crouchHeld && !now.jump && !now.attack);
    touch.Up(1);
  }
  // A little beside the button still counts, on both sides of it.
  for (const float degrees : {40.0f, -25.0f}) {
    const float c = std::cos(degrees * 0.01745329f), s = std::sin(degrees * 0.01745329f);
    const int before = touch.Flicks();
    touch.Down(1, crouch.x, crouch.y);
    touch.Move(1, crouch.x + (upX * c - upY * s) * 60, crouch.y + (upX * s + upY * c) * 60);
    CHECK(touch.Flicks() == before + 1 && touch.LastFlick() == TouchButton::Jump);
    touch.Up(1);
    Read(touch);
  }

  // In the air there is nothing to flick to: the finger stays on Crouch, for a ground blast.
  touch.SetHints(InAir());
  const int before = touch.Flicks();
  touch.Down(1, crouch.x, crouch.y);
  touch.Move(1, crouch.x + upX * 70, crouch.y + upY * 70);
  now = Read(touch);
  CHECK(touch.Flicks() == before && !touch.GetFlick() && now.crouchHeld && !now.jump);
  touch.Up(1);

  // Larger buttons, a longer way
  touch.SetHints(OnGround());
  touch.SetSize(1.3f);
  const auto large = PlaceOf(touch, TouchButton::Crouch);
  CHECK(IsNear(large.radius, crouch.radius * 1.3f));
  touch.Down(1, large.x, large.y);
  touch.Move(1, large.x + upX * way * 0.5f, large.y + upY * way * 0.5f);
  CHECK(touch.Flicks() == before);
  touch.Move(1, large.x + upX * way * 0.62f, large.y + upY * way * 0.62f);
  CHECK(touch.Flicks() == before + 1);
}

// In water Attack is the button that moves him. What a button does is decided when the finger comes down.
static void TestSwimming() {
  TouchControls touch = Make(Mode::Play, Style::Phone);
  TouchHints water = InAir();
  water.attackSwims = true;
  touch.SetHints(water);
  Press(touch, 1, TouchButton::Attack);
  CHECK(Read(touch).swim == 1);
  touch.SetHints(InAir()); // he leaves the water
  CHECK(Read(touch).swim == 1 && Read(touch).attackHeld);
  touch.Up(1);
  Press(touch, 1, TouchButton::Attack);
  const auto now = Read(touch);
  CHECK(now.swim == 0 && now.attack);
  touch.SetHints(water); // he falls into it with the finger on Attack
  CHECK(Read(touch).swim == 0);
}

// The Android app: no buttons in the menus, and none while the player only watches
static void TestPhone() {
  TouchControls touch = Make(Mode::Play, Style::Phone);
  CHECK(!touch.ShowsPlayButtons()); // no level with Vexx yet
  touch.Down(1, 500, 300);
  auto now = Read(touch);
  CHECK(now.confirm && now.jump && (now.menu & MenuButton::kA) != 0 && now.degreesRight == 0); // a tap anywhere skips a movie
  touch.Up(1);
  Press(touch, 1, TouchButton::Pause); // it is not there
  CHECK((Read(touch).menu & MenuButton::kStart) == 0);
  touch.LetGo();

  touch.SetHints(OnGround());
  CHECK(touch.ShowsPlayButtons());
  touch.Down(1, 0, 300);
  touch.Move(1, 500, 300);
  CHECK(IsNear(Read(touch).right, 1) && IsNear(touch.GetStick()->x, 500 - TouchControls::kStickRadius)); // the stick follows a thumb that goes past its edge
  touch.Move(1, 300, 300);
  CHECK(IsNear(Read(touch).right, -1) && IsNear(touch.GetStick()->x, 300 + TouchControls::kStickRadius));
  touch.LetGo();
  Press(touch, 1, TouchButton::Claws); // the button of the power only lights the claws
  now = Read(touch);
  CHECK(now.claws && !now.goBehind && now.swim == 0 && !now.confirm);
  touch.LetGo();
  Press(touch, 1, TouchButton::Camera);
  now = Read(touch);
  CHECK(now.goBehind && !now.claws);
  touch.LetGo();
  for (const auto& a : touch.Places()) { // all inside, and not over each other
    CHECK(a.x - a.radius >= -160 && a.x + a.radius <= 840 && a.y - a.radius >= 0 && a.y + a.radius <= 480);
    for (const auto& b : touch.Places())
      CHECK(a.button == b.button || std::hypot(a.x - b.x, a.y - b.y) > a.radius + b.radius);
  }

  // What the thumb feels: a press, more for a flick, most when the claws light. All sizes of the setting fit the screen.
  touch.TakeBuzz();
  Press(touch, 1, TouchButton::Jump);
  auto buzz = touch.TakeBuzz();
  CHECK(buzz && buzz->milliseconds == 15 && !touch.TakeBuzz());
  touch.LetGo();
  const auto crouch = PlaceOf(touch, TouchButton::Crouch), jump = PlaceOf(touch, TouchButton::Jump);
  touch.Down(1, crouch.x, crouch.y);
  touch.Move(1, (crouch.x + jump.x) / 2, (crouch.y + jump.y) / 2);
  buzz = touch.TakeBuzz();
  CHECK(touch.Flicks() == 1 && buzz && buzz->milliseconds == 30);
  touch.LetGo();
  TouchHints burning = OnGround();
  burning.isBurning = true;
  touch.SetHints(burning);
  buzz = touch.TakeBuzz();
  CHECK(buzz && buzz->strength == 1);
  touch.SetHints(burning);
  CHECK(!touch.TakeBuzz());
  touch.SetHints(OnGround());
  for (const float size : {0.8f, 1.4f}) {
    touch.SetSize(size);
    for (const auto& a : touch.Places()) {
      CHECK(a.x - a.radius >= -160 && a.x + a.radius <= 840 && a.y - a.radius >= 0 && a.y + a.radius <= 480);
      for (const auto& b : touch.Places())
        CHECK(a.button == b.button || std::hypot(a.x - b.x, a.y - b.y) > a.radius + b.radius);
    }
  }
  touch.SetSize(1);
  touch.SetOpacity(0.5f);
  CHECK(touch.Opacity() == 0.5f);
  TouchControls classic = Make();
  classic.SetOpacity(0.5f);
  Press(classic, 1, TouchButton::Jump);
  CHECK(classic.Opacity() == 1 && !classic.TakeBuzz()); // a computer has neither

  TouchHints scene = OnGround(); // a scene: Pause stays, and a tap anywhere else is A
  scene.isWatching = true;
  touch.SetHints(scene);
  CHECK(!touch.ShowsPlayButtons());
  Press(touch, 1, TouchButton::Attack);
  now = Read(touch);
  CHECK(!now.attack && now.jump && (now.menu & MenuButton::kA) != 0);
  touch.LetGo();
  Press(touch, 1, TouchButton::Pause);
  CHECK((Read(touch).menu & MenuButton::kStart) != 0);
  touch.LetGo();

  for (const Mode mode : {Mode::Menu, Mode::Page}) { // the menus are tapped themselves
    touch.SetMode(mode);
    CHECK(touch.Places().empty() && !touch.ShowsPlayButtons());
    touch.Down(1, 700, 400);
    const auto finger = touch.TakeFinger();
    CHECK(finger && Read(touch).menu == 0);
    touch.Up(1);
    touch.TakeFinger();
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

// Somebody asks for a race: Yes is A, No is X. A tap beside them must not say Yes.
static void TestAnswers() {
  TouchControls touch = Make(Mode::Play, Style::Phone);
  TouchHints asked = OnGround();
  asked.isWatching = true;
  asked.answers = {{200, 380, 260, 410, 3}, {262, 380, 320, 410, 2}};
  touch.SetHints(asked);
  const auto tap = [&](float x, float y) {
    touch.Down(1, x, y);
    const auto controls = Read(touch);
    touch.Up(1);
    Read(touch);
    return controls;
  };
  CHECK(tap(230, 395).menu == (MenuButton::kA | MenuButton::kAny)); // not Start, which would open the pause menu
  CHECK(tap(290, 395).menu == (MenuButton::kX | MenuButton::kAny));
  const auto beside = tap(450, 200);
  CHECK(beside.menu == 0 && !beside.confirm && !beside.jump);
  CHECK((tap(PlaceOf(touch, TouchButton::Pause).x, PlaceOf(touch, TouchButton::Pause).y).menu & MenuButton::kStart) != 0);
  asked.answers.clear();
  touch.SetHints(asked);
  CHECK(tap(450, 200).confirm);
}

static void TestFly() {
  TouchControls touch;
  touch.SetArea({0, 0, 900, 400}, {0, 0, 900, 400});
  touch.SetMode(TouchControls::Mode::Play);
  touch.Show();
  const auto flies = [&] {
    const auto places = touch.Places();
    for (const auto& place : places)
      if (place.button == TouchButton::Fly) {
        touch.Down(1, place.x, place.y);
        const bool first = Read(touch).flyToggle, second = Read(touch).flyToggle;
        touch.Up(1);
        CHECK(!second); // once for each tap
        return first;
      }
    return false;
  };
  for (const auto style : {TouchControls::Style::Phone, TouchControls::Style::Classic}) {
    touch.SetStyle(style);
    TouchHints hints;
    hints.hasVexx = true;
    touch.SetHints(hints);
    CHECK(!flies());
    hints.canFly = true; // the cheat is on
    touch.SetHints(hints);
    CHECK(flies());
  }
}

int main() {
  TestFly();
  TestAnswers();
  TestMenuFinger();
  TestStick();
  TestTogether();
  TestButtons();
  TestFlick();
  TestSwimming();
  TestPhone();
  TestMenus();
  TestHiding();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
