// Tests the clocks on the screen.
#include "link_builder.hpp"
#include "menu/countdowns.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::printf("Line %d: this is wrong: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while (false)

using Parts = std::vector<TextPart>;

static void Tell(Countdowns& all, Parts parts, std::size_t object = 3) {
  const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("JCntDwn.", std::move(parts))})}));
  all.Handle(object, links.All()[0].events[0].parameters);
}

// How often a time was over
static int Run(Countdowns& all, float seconds) {
  int over = 0;
  for (int i = 0; i < std::lround(seconds * 60); ++i)
    over += static_cast<int>(all.Update(1 / 60.0f).size());
  return over;
}

static void TestTime() {
  Countdowns all;
  Tell(all, {Value("a", 1), Value("t", 5), Value("d", 2)});
  CHECK(all.Get().size() == 1 && all.Get()[0].opacity == 0);
  CHECK(Run(all, 1) == 0 && all.Get()[0].time == 5 && !all.TakeTick()); // it slides in first
  Run(all, 0.25f);
  CHECK(all.Get()[0].opacity == 1);
  CHECK(Run(all, 4) == 0 && all.Get()[0].time > 0.9f && all.Get()[0].time < 1.1f && all.TakeTick() && !all.TakeTick());
  CHECK(Run(all, 1.2f) == 1);
  Run(all, 2);
  CHECK(all.Get().empty());
}

static void TestActions() {
  Countdowns all;
  Tell(all, {Value("a", 1), Value("t", 10), Words("n", "door")});
  Tell(all, {Value("a", 1), Value("t", 20), Words("n", "stone")}, 4);
  Run(all, 3.2f); // two seconds since it runs
  CHECK(all.Get().size() == 2 && std::fabs(all.Get()[0].time - 8) < 0.1f);
  Tell(all, {Value("a", 4), Value("t", 1), Words("n", "door")});
  CHECK(std::fabs(all.Get()[0].time - 9) < 0.1f);
  Tell(all, {Value("a", 4), Value("t", 100), Words("n", "door")});
  CHECK(all.Get()[0].time == 10); // never more than at the start
  Tell(all, {Value("a", 32), Words("n", "door")});
  Run(all, 1);
  CHECK(all.Get()[0].time == 10);
  Tell(all, {Value("a", 64), Words("n", "door")});
  Run(all, 1);
  CHECK(all.Get()[0].time < 9.1f);
  Tell(all, {Value("a", 2), Words("n", "door")});
  CHECK(all.Get()[0].time == 10);
  Tell(all, {Value("a", 8), Words("n", "door")});
  Run(all, 2);
  CHECK(all.Get().size() == 1 && all.Get()[0].name == "stone");
  Tell(all, {Value("a", 16)});
  CHECK(Run(all, 2) == 0);
  CHECK(all.Get().empty());
  Tell(all, {Value("a", 1), Value("t", 1), Value("k", 1)}); // counts up
  CHECK(Run(all, 2.1f) == 0 && Run(all, 0.3f) == 1);
}

static void TestText() {
  Countdown one;
  one.time = 29.01f;
  CHECK(one.Text() == "30");
  one.digits = 2;
  one.decimals = 1;
  CHECK(one.Text() == "29.0");
  one.time = 4.55f;
  CHECK(one.Text() == " 4.5");
  one.decimals = 0;
  one.hasMinutes = true;
  one.time = 65;
  CHECK(one.Text() == "1:05");
}

int main() {
  TestTime();
  TestActions();
  TestText();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
