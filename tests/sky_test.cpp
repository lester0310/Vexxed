// Tests of the time of day and of the places of the sky.
#include "game/sky.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <memory>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.001f) { return std::fabs(a - b) < most; }

// The time after the links of one object
static float StartOf(Parts links, bool holds = true) {
  LinkedLevel level;
  level.objects.push_back({1, "", std::make_shared<LinkedLevel::Type>(), kNoChange, ReadLinks(Group("actor", std::move(links)))});
  DayClock clock;
  SetStartTime(level, [&](const Link&) { return holds; }, clock);
  return clock.Fraction();
}

static void TestClock() {
  DayClock clock;
  CHECK(clock.Fraction() == 0.5f);
  for (int i = 0; i < 45 * 60; ++i)
    clock.Advance(1); // half a day in 45 minutes
  CHECK(Near(clock.Fraction(), 0, 0.0001f) || Near(clock.Fraction(), 1, 0.0001f));
  clock.SetFraction(-0.25);
  CHECK(clock.Fraction() == 0.75f);
  clock.SetFraction(NAN);
  CHECK(clock.Fraction() == 0.75f);
  clock.SetFraction(1 - 1e-12);
  CHECK(clock.Fraction() >= 0 && clock.Fraction() < 1);

  const auto channel = [](double number, double app, double value) {
    return LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", number), Value("app", app), Value("v", value)})});
  };
  CHECK(StartOf({}) == 0.5f && Near(StartOf({channel(28, 0, 0.65)}), 0.65f));
  CHECK(StartOf({channel(1, 0, 0.65)}) == 0.5f && StartOf({channel(28, 0, 0.65)}, false) == 0.5f);
  const auto time = [](double a, double h, double m) {
    return LinkOf(Cause("Setup"), {Event("tod.", {Value("a", a), Value("h", h), Value("m", m)})});
  };
  CHECK(Near(StartOf({time(0, 16, 0)}), 4 / 24.0f)); // 16 hours after noon
  CHECK(Near(StartOf({time(1, 4, 0)}), 4 / 24.0f) && Near(StartOf({time(1, 0, 30)}), 12.5f / 24));
  CHECK(StartOf({LinkOf(Cause("Timer Expired"), {Event("tod.", {Value("h", 3)})})}) == 0.5f);
}

static void TestColors() {
  CHECK(StarStrength(0) == 1 && StarStrength(0.5f) == 0 && Near(StarStrength(5 / 23.999f), 0.5f) && StarStrength(1) == 1);
  CHECK(StarStrength(4.5f / 24) < 1 && StarStrength(4.5f / 24) > 0.5f);
  CHECK(SkyColorOffset(0.5f) == 1);
}

static void TestPlaces() {
  const std::array<float, 3> camera{10, 20, 30};
  Level::Backdrop backdrop;
  backdrop.place = PlaceObject({1, 2, 3}, {}, {2, 2, 2});
  const auto stars = PlaceBackdrop(backdrop, camera, 0, 0);
  CHECK(stars[0][3] == 10 && stars[1][3] == 20 && stars[2][3] == 30 && stars[0][0] == 2);
  backdrop.kind = Level::Backdrop::Kind::WithOffset;
  backdrop.turnSeconds = {0, -100, 0};
  const auto clouds = PlaceBackdrop(backdrop, camera, 0, 25); // a quarter turn, backwards
  CHECK(clouds[0][3] == 11 && clouds[1][3] == 22 && clouds[2][3] == 33);
  CHECK(Near(Transform(clouds, {0, 0, 1})[0], 9) && Near(Transform(clouds, {0, 0, 1})[2], 33));

  backdrop.kind = Level::Backdrop::Kind::Sun;
  backdrop.orbit.radiusX = 10;
  backdrop.orbit.radiusZ = 8;
  const auto sun = PlaceBackdrop(backdrop, camera, 0, 0);
  CHECK(Near(sun[0][3], 510) && Near(sun[1][3], 20) && Near(sun[2][3], 30));
  // It is a flat picture without height. Its flat side faces the camera, and it is 100 units large.
  const auto side = Transform(sun, {0, 1, 0});
  CHECK(Near(std::fabs(side[0] - 510), 100, 0.1f) && Near(side[1], 20, 0.1f) && Near(side[2], 30, 0.1f));
  backdrop.orbit.period = 40; // a quarter of its own time, not of the day
  const auto later = PlaceBackdrop(backdrop, camera, 0.9f, 10);
  CHECK(Near(later[0][3], 10, 0.01f) && Near(later[2][3], 530, 0.01f));
  // Where it begins is an angle in degrees (CSun::Setup), for both kinds of time: 90 is a quarter of the way.
  backdrop.orbit.phase = 90;
  const auto begun = PlaceBackdrop(backdrop, camera, 0.9f, 0);
  CHECK(Near(begun[0][3], 10, 0.01f) && Near(begun[2][3], 530, 0.01f));
  backdrop.orbit.period = 0;
  const auto atNoon = PlaceBackdrop(backdrop, camera, 0, 0);
  CHECK(Near(atNoon[0][3], 10, 0.01f) && Near(atNoon[2][3], 530, 0.01f));
  backdrop.orbit = {};
  CHECK(std::isfinite(PlaceBackdrop(backdrop, camera, 0, 0)[0][0])); // no way at all
}

int main() {
  TestClock();
  TestColors();
  TestPlaces();
  std::printf(failures == 0 ? "All sky tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
