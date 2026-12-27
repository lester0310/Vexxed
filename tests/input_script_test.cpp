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
  vexxed::ControllerWatch watch;
  CHECK(!watch.Update(false, false, true) && !watch.Update(true, false, false) && !watch.Update(false, false, false)); // never used
  CHECK(!watch.Update(true, true, false) && !watch.Update(true, false, false));
  CHECK(watch.Update(false, false, false) && !watch.Update(false, false, false)); // gone, only once
  CHECK(!watch.Update(true, true, false) && !watch.Update(true, false, true) && !watch.Update(false, false, false)); // the keyboard was used last
  std::printf(failures == 0 ? "All input script tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
