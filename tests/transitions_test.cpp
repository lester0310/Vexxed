// Checks how animations change into each other, with made-up lists.
#include "animation/transitions.hpp"

#include "link_builder.hpp"

#include <cmath>
#include <cstdio>

using vexxed::Transition;
using vexxed::Transitions;

static int failures = 0;

static void Check(bool holds, const char* text, int line) {
  if (!holds) {
    std::printf("%s:%d: %s\n", __FILE__, line, text);
    ++failures;
  }
}
#define CHECK(condition) Check(condition, #condition, __LINE__)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

int main() {
  const auto step = [](Parts parts) { return Parts{Group("step", std::move(parts))}; };
  const auto lists = Transitions::Read(Group("actor", {
    Group("deft", {Value("blnd", 4), Value("time", 0.2), Value("fnsh", 0)}),
    Group("trns", {Group("tran", {Group("to", step({Value("blnd", 0), Value("time", 0)}), "flare_kick"), Group("to", step({Value("time", 0.4)}), "fall")}, "jump"),
                   Group("tran", {Group("to", step({Value("blnd", 3), Value("time", 1)}), "jump")}, "idle")})}));
  CHECK(lists.Between("jump", "flare_kick").IsOver(0) && lists.Between("jump", "flare_kick").Amount(0) == 1);
  const Transition fall = lists.Between("Jump", "fall"), usual = lists.Between("fall", "jump"), slowEnd = lists.Between("idle", "jump");
  CHECK(Near(fall.seconds, 0.4f) && fall.curve == Transition::Curve::SlowBoth); // the usual curve
  CHECK(Near(usual.seconds, 0.2f) && Near(usual.Amount(0.1f), 0.5f) && usual.Amount(0.02f) < 0.05f && usual.IsOver(0.2f) && !usual.IsOver(0.19f));
  CHECK(Near(slowEnd.Amount(0.5f), 0.7071f) && slowEnd.Amount(0) == 0);
  CHECK(Transitions::Read(Group("actor", {})).Between("a", "b").IsOver(0)); // at once
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
