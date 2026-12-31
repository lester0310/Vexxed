// Tests of input from a text.
#include "input/controller_watch.hpp"
#include "input/input_script.hpp"

#include <cstdio>

using vexxed::InputScript;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

int main() {
  std::string error;
  const auto script = InputScript::Parse("# run\n0 2 forward 0.5\n\n  1 1.5 jump # up\n1 2 right -1\n0 9 crouch", error);
  CHECK(script.has_value());
  if (script) {
    const auto first = script->At(-1, 0), pressed = script->At(0.99f, 1), held = script->At(1, 1.01f), late = script->At(1.99f, 2);
    CHECK(first.forward == 0.5f && first.right == 0 && !first.jump && !first.jumpHeld && first.crouchHeld && !first.attack);
    CHECK(pressed.jump && pressed.jumpHeld && pressed.right == -1);
    CHECK(!held.jump && held.jumpHeld);
    CHECK(late.forward == 0 && late.right == 0 && late.crouchHeld);
  }
  if (const auto model = InputScript::Parse("1 2 model", error); model)
    CHECK(model->At(0.99f, 1).changeModel && !model->At(1, 1.01f).changeModel);
  else
    CHECK(false);
  CHECK(InputScript::Parse("", error).has_value());
  CHECK(InputScript::Parse("  1 2 attack  ", error).has_value());
  for (const char* wrong : {"1 2", "1 2 flies", "2 1 jump", "1 2 forward 3", "1 2 forward x", "a b jump", "1 2 jump 1 1"})
    CHECK(!InputScript::Parse(wrong, error));
  if (const auto fingers = InputScript::Parse("1 2 finger 0.25 0.5\n3 4 finger 0.95 0.85 0.95 0.5 # a flick", error); fingers && fingers->HasFingers()) {
    vexxed::TouchControls touch;
    touch.SetStyle(vexxed::TouchControls::Style::Phone);
    touch.SetArea({0, 0, 640, 480}, {0, 0, 640, 480});
    touch.Show();
    vexxed::TouchHints played;
    played.hasVexx = true;
    touch.SetHints(played);
    fingers->MoveFingers(touch, {0, 0, 640, 480}, 0.9f, 1.1f);
    CHECK(touch.GetStick() && touch.GetStick()->isHeld && touch.GetStick()->x == 160);
    fingers->MoveFingers(touch, {0, 0, 640, 480}, 1.9f, 2.1f);
    CHECK(!touch.GetStick()->isHeld);
    vexxed::TouchHints hints;
    hints.hasVexx = hints.canFlick = true;
    touch.SetHints(hints);
    fingers->MoveFingers(touch, {0, 0, 640, 480}, 2.9f, 3.1f);
    CHECK(touch.IsHeld(vexxed::TouchButton::Crouch) && touch.Flicks() == 0);
    fingers->MoveFingers(touch, {0, 0, 640, 480}, 3.1f, 3.6f);
    CHECK(touch.Flicks() == 1 && touch.IsHeld(vexxed::TouchButton::Jump));
    fingers->MoveFingers(touch, {0, 0, 640, 480}, 3.6f, 4.1f);
    CHECK(!touch.IsHeld(vexxed::TouchButton::Jump));
  } else
    CHECK(false);
  for (const char* wrong : {"1 2 finger", "1 2 finger 0.5", "1 2 finger 0.5 0.5 0.5", "2 1 finger 0.5 0.5", "1 2 finger 0.5 0.5 0.5 0.5 0.5"})
    CHECK(!InputScript::Parse(wrong, error));
  vexxed::ControllerWatch watch;
  CHECK(!watch.Update(false, false, true) && !watch.Update(true, false, false) && !watch.Update(false, false, false)); // never used
  CHECK(!watch.Update(true, true, false) && !watch.Update(true, false, false));
  CHECK(watch.Update(false, false, false) && !watch.Update(false, false, false)); // gone, only once
  CHECK(!watch.Update(true, true, false) && !watch.Update(true, false, true) && !watch.Update(false, false, false)); // the keyboard was used last
  std::printf(failures == 0 ? "All input script tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
