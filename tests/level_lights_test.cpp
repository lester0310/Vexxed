// Tests of the lights of a level: their settings, which of them reach an object, and the links that change them.
#include "game/level_lights.hpp"
#include "game/level_links.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace vexxed;
using Bytes = std::array<std::uint8_t, 3>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static LevelLight LightOf(const char* code, Parts settings) {
  auto light = LevelLight::OfKind(code).value_or(LevelLight());
  light.Apply(Group("actor_variables", std::move(settings)));
  return light;
}

static void TestSettings() {
  CHECK(!LevelLight::OfKind("Clouds") && !LevelLight::OfKind("Static Light Ambient"));
  const auto sun = LightOf("Static Light Sun", {Value("lightcolor", 0x336699), Value("lightintensity", 1.5), Value("suntype", 1)});
  CHECK(sun.kind == LevelLight::Kind::Sun && sun.hasPlace && !sun.isDynamic && sun.strength == 1.5f);
  CHECK(Near(sun.color[0], 0x99 / 255.0f) && Near(sun.color[2], 0x33 / 255.0f)); // red is the lowest byte
  CHECK(LightOf("Static Light Point", {}).strength == 0.5f);
  const auto special = LightOf("Dynamic Light Point", {Value("dynamiconly", 1)});
  CHECK(special.isForCharacters && !special.isDynamic);
}

static void TestTuning() {
  LevelTuning tuning;
  CHECK(!LevelTuning::IsChannel(48) && !LevelTuning::IsChannel(52) && !LevelTuning::IsChannel(62) && !LevelTuning::IsChannel(69));
  CHECK(Near(tuning.Factor(), 105 / 64.0f));
  CHECK((LevelLights(tuning).Ambient(LitKind::Object) == Bytes{85, 85, 85}));
  CHECK((LevelLights(tuning).Ambient(LitKind::World) == Bytes{133, 133, 133}));
  tuning.Set(50, 0.5f);
  tuning.Set(51, 0);
  tuning.Set(65, 0.75f);
  tuning.Set(66, 0);
  CHECK(tuning.Get(65) == 0.75f && tuning.Get(49) == 1 && tuning.Get(5) == 0);
  CHECK((LevelLights(tuning).Ambient(LitKind::Character) == Bytes{36, 18, 0}));
  CHECK((LevelLights(tuning).Ambient(LitKind::World) == Bytes{109, 91, 72}));
  tuning.Set(63, 1);
  CHECK(tuning.Factor() == 1);
}

static void TestChoice() {
  const Parts white = {Value("lightcolor", 0xFFFFFF), Value("lightintensity", 1), Value("suntype", 1)};
  LevelLights lights;
  lights.Add(LightOf("Static Light Sun", white), {0, 100, 0}, 1);
  lights.Add(LightOf("Static Light Point", white), {20, 0, 0}, 10);
  lights.Add(LightOf("Dynamic Light Point", white), {-20, 0, 0}, 20);
  lights.Add(LightOf("Dynamic Light Point", white), {0, 0, 0}, 20, false); // is off
  const auto choose = [&](LitKind kind, Vector at) { return lights.Choose(kind, at); };
  CHECK(choose(LitKind::None, {}).count == 0);
  CHECK(choose(LitKind::Object, {}).count == 1 && choose(LitKind::Object, {}).numbers[0] == 0);
  const auto near = choose(LitKind::Character, {16, 0, 0});
  CHECK(near.count == 2 && near.numbers[0] == 1 && near.numbers[1] == 0); // the nearest first
  CHECK(choose(LitKind::Object, {15, 0, 0}).count == 1);                  // just too far away
  // Its own light is stored in the level, so that only a dynamic one is added, wherever it is.
  const auto world = choose(LitKind::World, {16, 0, 0});
  CHECK(world.count == 1 && world.numbers[0] == 2);

  for (int i = 1; i <= 5; ++i)
    lights.Add(LightOf("Static Light Point", white), {0, 0, static_cast<float>(10 - i)}, 100);
  const auto many = choose(LitKind::Object, {});
  CHECK(many.count == 4 && many.numbers[0] == 7 && many.numbers[3] == 4);
}

static void TestChip() {
  LevelLights lights;
  lights.Add(LightOf("Static Light Sun", {Value("lightcolor", 0x0080FF), Value("lightintensity", 1)}), {1, 2, 3}, 1);
  lights.Add(LightOf("Static Light Point", {Value("lightcolor", 0xFFFFFF), Value("lightintensity", 4)}), {1, 2, 3}, 20);
  const auto sun = lights.Get(LitKind::Object, 0);
  CHECK((sun.color == Bytes{127, 64, 0}) && sun.linear == 0 && Near(sun.constant, 0.57f));
  CHECK((sun.position == Vector{1000, 2000, 3000})); // no place, only a direction
  // Brighter than the chip can store: it fades later instead.
  const auto lamp = lights.Get(LitKind::Object, 1);
  CHECK((lamp.color == Bytes{255, 255, 255}) && Near(lamp.constant, 0.285f) && (lamp.position == Vector{1, 2, 3}));
  CHECK(Near((lamp.constant + lamp.linear * 10) / lamp.constant, 20));
  CHECK(Near(lights.Get(LitKind::Character, 1).constant, 0.19f)); // characters get half more
}

static void TestLinks() {
  const auto set = [](double channel, double value) { return Event("ChCh", {Value("tach", channel), Value("v", value)}); };
  LinkedLevel level;
  const auto type = std::make_shared<LinkedLevel::Type>();
  level.objects.push_back({1, "", type, kNoChange, ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {set(38, 2), set(39, 0.5), set(41, 1)})}))});
  level.objects[0].light = LightOf("Static Light Sun", {});
  level.objects.push_back({2, "", type, kNoChange, ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {set(38, 9), set(63, 0.25)})}))}); // is no light
  LevelLinks links(level);
  CHECK((links.Lights().Get(LitKind::Object, 0).color == Bytes{0, 0, 0}));
  LevelLinks::Output output;
  links.Update(0.01f, nullptr, 0.5f, output);
  links.Update(0.01f, nullptr, 0.5f, output);
  CHECK((links.Lights().Get(LitKind::Object, 0).color == Bytes{127, 0, 255}));
  CHECK(links.Lights().Tuning().leastLight == 0.25f && links.Lights().Tuning().world == 1);
}

int main() {
  TestSettings();
  TestTuning();
  TestChoice();
  TestChip();
  TestLinks();
  std::printf(failures == 0 ? "All light tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
