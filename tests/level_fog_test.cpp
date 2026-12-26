// Tests of the fog of a level: its settings, how far one can see in it, and the links that change it.
#include "game/level_fog.hpp"
#include "game/level_links.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <memory>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.001f) { return std::fabs(a - b) < most; }

static LevelFog FogOf(Parts settings) {
  LevelFog fog;
  fog.Apply(Group("actor_variables", std::move(settings)));
  return fog;
}

static void TestSettings() {
  CHECK(!LevelFog().IsOn());
  const LevelFog fog = FogOf({Value("f_f", 1), Value("f_bd", 60), Value("f_ed", 175), Value("f_t", 0.1), Value("f_c", 0x336699)});
  CHECK(fog.IsOn() && fog.nearest == 60 && fog.farthest == 175 && fog.thickness == 0.1f);
  CHECK((fog.Bytes() == std::array<std::uint8_t, 3>{0x99, 0x66, 0x33})); // red is the lowest byte
  CHECK(!FogOf({Value("f_t", 0.5), Value("f_ed", NAN)}).IsOn());
}

static void TestDistances() {
  // Full thickness: the start is taken from the end.
  const auto thick = FogOf({Value("f_bd", 10), Value("f_ed", 300)}).ForChip();
  CHECK(thick.start == 10 && thick.end == 290);
  CHECK(thick.Strength(5) == 0 && thick.Strength(150) == 0.5f && thick.Strength(400) == 1);
  // Half of it: divided twice
  const auto thin = FogOf({Value("f_bd", 50), Value("f_ed", 700), Value("f_t", 0.5)}).ForChip();
  CHECK(thin.start == 50 && Near(thin.end, 2600, 0.01f));
  CHECK(FogOf({Value("f_t", 0.001)}).ForChip().end == 100000 && FogOf({Value("f_t", 0)}).ForChip().end == 100000);
  CHECK(FogOf({Value("f_t", 2), Value("f_ed", 50)}).ForChip().end == 50); // thicker than 1 does not exist
  CHECK((LevelFog::Range{4, 4}.Strength(9)) == 0);
}

static void TestLinks() {
  const auto set = [](double channel, double value) { return Event("ChCh", {Value("tach", channel), Value("v", value)}); };
  LinkedLevel level;
  level.fog.flags = 1;
  level.fog.color = {1, 0, 0.5f};
  // Red follows the time of day: 0.7 - cos(day), from 0.05 to 0.9
  const auto day = Event("CoCh", {Value("tach", 34), Value("app", 1), Value("min", 0.05), Value("max", 0.9), Value("cha", 36), Value("a", 360),
                                  Value("ae", 1), Value("chb", 1), Value("b", 0.7), Value("e1", 7), Value("e1m", -1)});
  level.objects.push_back({1, "", std::make_shared<LinkedLevel::Type>(), kNoChange,
                           ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {day, set(31, 0.95), set(32, 3), set(33, 30), set(36, 7)})}))});
  LevelLinks links(level);
  LevelLinks::Output output;
  CHECK(links.Fog().color[0] == 1);
  links.Update(0.01f, nullptr, 0.5f, output);
  links.Update(0.01f, nullptr, 0.5f, output);
  CHECK(links.Fog().thickness == 0.95f && links.Fog().nearest == 3 && links.Fog().farthest == 30);
  CHECK(Near(links.Fog().color[0], 0.9f) && links.Fog().color[1] == 0 && links.Fog().color[2] == 1);
  links.Update(0.01f, nullptr, 0.25f, output);
  CHECK(Near(links.Fog().color[0], 0.7f));
  links.Update(0.01f, nullptr, 0, output);
  CHECK(Near(links.Fog().color[0], 0.05f));
}

int main() {
  TestSettings();
  TestDistances();
  TestLinks();
  std::printf(failures == 0 ? "All fog tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
