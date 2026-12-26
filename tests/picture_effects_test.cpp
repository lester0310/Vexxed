// Tests what changes the finished picture.
#include "game/picture_effects.hpp"
#include "link_builder.hpp"
#include "menu/screen_texts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

static void Tell(WaterWarp& warp, Parts parts) {
  const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Entered"), {Event("PostWW", std::move(parts))})}));
  warp.Handle(links.All()[0].events[0].parameters);
}

static void Tell(PictureEffects& effects, const char* name, Parts parts) {
  const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Entered"), {Event(name, std::move(parts))})}));
  effects.Handle(links.All()[0].events[0]);
}

static void TestEffects() {
  PictureEffects effects;
  Tell(effects, "PostWW", {Value("a", 1), Value("c", 0xFFFFFF)});
  Tell(effects, "PostRB", {Value("a", 1), Value("c", 0x8000FF)});
  CHECK(!effects.Water().IsOn() && effects.Blur() && (*effects.Blur())[0] == 1 && (*effects.Blur())[1] == 0);
  Tell(effects, "PostWW", {Value("a", 2)}); // ends only its own kind
  CHECK(effects.Blur().has_value());
  Tell(effects, "PostWW", {Value("a", 1), Value("gf", 1)}); // both
  CHECK(effects.Water().IsOn() && effects.Blur());
  Tell(effects, "PostRB", {Value("a", 2)});
  CHECK(effects.Water().IsOn() && !effects.Blur());
}

static void TestTraces() {
  PictureEffects effects;
  Tell(effects, "PostRB", {Value("a", 1), Value("c", 0)});
  Tell(effects, "PostMB", {Value("a", 1), Value("al", 0.5)});
  CHECK(effects.Traces() == 0.5f && !effects.Blur());
  Tell(effects, "PostMB", {Value("a", 2), Value("al", 0.5)});
  CHECK(effects.Traces() == 0);
  Tell(effects, "PostMB", {Value("a", 1), Value("al", 0.1), Value("gf", 1)});
  Tell(effects, "PostSH", {Value("a", 1)}); // shows nothing itself, but ends the others
  CHECK(effects.Traces() == 0);
}

static void TestTexts() {
  const auto show = [](ScreenTexts& texts, Parts parts) {
    const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Entered"), {Event("Display message", std::move(parts))})}));
    texts.Show(links.All()[0].events[0].parameters);
  };
  ScreenTexts texts;
  show(texts, {Words("text", "ROUND 5"), Value("time", 2), Value("scrx", 0.5), Value("scry", 0.5), Value("scale", 2)});
  show(texts, {Words("text", "right"), Value("horz", 2), Value("vert", 1)});
  CHECK(texts.Get().size() == 2 && texts.Get()[0].text == "ROUND 5" && texts.Get()[0].partLeft == 0.5f && texts.Get()[0].size == 2);
  CHECK(texts.Get()[1].partLeft == 1 && texts.Get()[1].partUp == 0 && texts.Get()[1].size == 1);
  texts.Update(1.9f);
  CHECK(texts.Get().size() == 2);
  texts.Update(0.2f);
  CHECK(texts.Get().size() == 1);
  texts.Update(3); // five seconds, if the link does not say it
  CHECK(texts.Get().empty());
}

int main() {
  TestEffects();
  TestTraces();
  TestTexts();
  WaterWarp warp;
  CHECK(!warp.IsOn());
  Tell(warp, {Value("a", 1), Value("c", 0xFF8000), Value("rs", 100)}); // the lowest byte is red
  CHECK(warp.IsOn() && warp.Color()[0] == 0 && std::fabs(warp.Color()[1] - 0.5f) < 0.01f && warp.Color()[2] == 1);

  const auto before = warp.PartAt(1, 2);
  float farthest = 0;
  bool isInside = true;
  for (int frame = 0; frame < 6000; ++frame) {
    warp.Update(1 / 60.0f);
    for (std::size_t row = 0; row < WaterWarp::kSide; ++row)
      for (std::size_t column = 0; column < WaterWarp::kSide; ++column)
        for (const float part : warp.PartAt(row, column))
          isInside = isInside && part >= -1e-5f && part <= 1 + 1e-5f; // never beside the picture
    farthest = std::max(farthest, std::fabs(warp.PartAt(1, 2)[0] - before[0]));
  }
  CHECK(isInside && farthest > 0.005f && farthest <= 2 * WaterWarp::kFarthest);

  Tell(warp, {Value("a", 2)});
  CHECK(!warp.IsOn());
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
