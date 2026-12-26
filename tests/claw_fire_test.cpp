// Checks the fire of Vexx's claws: what it costs, whom the balls look for, and how they fly. Needs no game files.
#include "player/claw_fire.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition)                                                                                               \
  do {                                                                                                                 \
    if (!(condition)) {                                                                                                \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                              \
      ++failures;                                                                                                      \
    }                                                                                                                  \
  } while (false)

using Target = ClawFire::Target;
constexpr float kStep = 1.0f / 60;

static Target At(std::size_t number, float x, float y, float z) { return {number, {x, y, z}, {x, y, z}, 0.5f}; }

static void TestPower() {
  ClawFire fire;
  fire.Light();
  int power = 300;
  for (int i = 0; i < 60; ++i)
    power = fire.Burn(power, kStep);
  CHECK(power >= 274 && power <= 276); // 25 in a second
  CHECK(fire.Burn(10, 1) == 0);
  CHECK(!fire.Throw(ClawFire::kCost - 1, {}, 0, {}));
  CHECK(fire.Throw(ClawFire::kCost, {}, 0, {}));
  CHECK(!fire.Throw(300, {}, 0, {})); // too soon
  fire.Update(0.3f, {}, {});
  CHECK(fire.Throw(300, {}, 0, {}));
}

static std::size_t Aim(ClawFire& fire, const std::vector<Target>& targets) {
  fire.Update(0.3f, {}, {});
  fire.Clear();
  CHECK(fire.Throw(300, {}, 0, targets));
  return fire.Balls().back().target;
}

static void TestTargets() { // he looks towards smaller z
  ClawFire fire;
  CHECK(Aim(fire, {}) == ClawFire::kNone);
  CHECK(Aim(fire, {At(1, 0, 0, 5)}) == ClawFire::kNone);   // behind him
  CHECK(Aim(fire, {At(1, 0, 0, -41)}) == ClawFire::kNone); // too far
  CHECK(Aim(fire, {At(1, 5, 0, -5)}) == ClawFire::kNone);  // 45 degrees to the side
  CHECK(Aim(fire, {At(1, 0, 5, -5)}) == ClawFire::kNone);  // or up
  const std::vector<Target> both = {At(1, 0, 0, -9), At(2, 1, 0, -5)};
  CHECK(Aim(fire, both) == 2);
  CHECK(Aim(fire, both) == 1); // now the other one
  CHECK(Aim(fire, both) == 2); // both again: the nearest
  fire.Light();
  CHECK(Aim(fire, both) == 2);
}

static void TestFlight() {
  const std::vector<Target> far = {At(7, 4, 2, -10)};
  ClawFire fire;
  CHECK(fire.Throw(300, {}, 0, far));
  CHECK(std::fabs(fire.Balls()[0].position[0] + 0.3f) < 0.001f); // from his left hand
  std::size_t hit = ClawFire::kNone;
  float time = 0;
  for (; time < 2 && hit == ClawFire::kNone; time += kStep)
    for (const auto& event : fire.Update(kStep, {}, far))
      hit = event.creature;
  CHECK(hit == 7);
  CHECK(time > 0.4f && time < 0.7f); // 11 at a speed of 20
  CHECK(fire.Balls().empty());

  // Without a target it flies straight ahead, and is gone after 4 seconds.
  ClawFire lost;
  CHECK(lost.Throw(300, {}, 0, {}));
  lost.Update(1, {}, {});
  CHECK(lost.Balls().size() == 1 && std::fabs(lost.Balls()[0].position[2] + 20) < 0.5f && std::fabs(lost.Balls()[0].position[1] - 0.3f) < 0.3f);
  const auto& events = lost.Update(3.1f, {}, {});
  CHECK(events.size() == 1 && events[0].isOver && lost.Balls().empty());
}

static void TestAim() {
  ClawFire fire;
  CHECK(!fire.Aim({}, 0));
  CHECK(fire.Throw(300, {}, 0, std::vector<Target>{At(3, 2, 1, -10)}));
  const auto aim = fire.Aim({}, 0);
  CHECK(aim && (*aim)[0] == 2 && (*aim)[1] == 1 && (*aim)[2] == -10);
  CHECK(!fire.Aim({}, 1.5f)); // he has turned away
  fire.Update(0.4f, {}, {});
  CHECK(fire.Aim({}, 0));
  fire.Update(0.2f, {}, {});
  CHECK(!fire.Aim({}, 0));
  CHECK(fire.Throw(300, {}, 0, {}));
  CHECK(fire.Aim({}, 0) && (*fire.Aim({}, 0))[2] < -9); // straight ahead
  CHECK(fire.Burn(1, 1) == 0 && !fire.Aim({}, 0)); // the fire has gone out
}

int main() {
  TestAim();
  TestPower();
  TestTargets();
  TestFlight();
  if (failures == 0)
    std::printf("All checks passed\n");
  return failures != 0;
}
