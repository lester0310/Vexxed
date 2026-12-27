// Tests of when the motor of the controller is on.
#include "game/rumble.hpp"

#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static LinkParameters Values(double strength, double time, double radius = 0, double edge = 1) {
  LinkParameters values;
  values.values = {{"ints", "", strength}, {"time", "", time}, {"rad", "", radius}, {"emlt", "", edge}};
  return values;
}

// How much of a second the motor is on
static float Share(Rumble& rumble, int frames = 60) {
  int on = 0;
  for (int i = 0; i < frames; ++i)
    on += rumble.Update(1 / 60.0f) ? 1 : 0;
  return static_cast<float>(on) / static_cast<float>(frames);
}

int main() {
  const auto start = [](const LinkParameters& values, const Vector& place = {}) {
    Rumble rumble;
    rumble.Start(values, place, {});
    return rumble;
  };
  Rumble full = start(Values(1, 2)), weak = start(Values(0.2, 2)), none;
  const float weakShare = Share(weak);
  CHECK(Share(full) > 0.95f && weakShare > 0.05f && weakShare < 0.4f && Share(none) == 0);
  Rumble brief = start(Values(1, 0.2));
  CHECK(Share(brief) > 0.2f && Share(brief) == 0);

  Rumble far = start(Values(1, 2, 10), {11, 0, 0}), near = start(Values(1, 2, 10), {9, 0, 0});
  CHECK(Share(far) == 0 && Share(near) > 0.9f);
  Rumble both = start(Values(1, 2));
  both.Start(Values(0.1, 9), {}, {}); // the weaker one is not felt
  CHECK(Share(both) > 0.9f && Share(both) > 0.9f && Share(both) < 0.2f);

  Rumble idle; // nobody has touched the controller for some seconds
  idle.Watch(false, 1.9f);
  idle.Start(Values(1, 2), {}, {});
  CHECK(Share(idle) > 0.95f);
  idle.Stop();
  idle.Watch(false, 2.5f);
  idle.Start(Values(1, 2), {}, {});
  CHECK(Share(idle) < 0.4f);
  idle.Stop();
  idle.Watch(false, 1);
  idle.Start(Values(1, 2), {}, {});
  CHECK(Share(idle) == 0);
  idle.Watch(true, 1);
  idle.Start(Values(1, 2), {}, {});
  CHECK(Share(idle) > 0.95f);

  LinkParameters stop;
  stop.values = {{"actn", "", 2}};
  Rumble killed = start(Values(1, 2));
  killed.Handle(stop);
  CHECK(Share(killed) == 0);
  return failures == 0 ? 0 : 1;
}
