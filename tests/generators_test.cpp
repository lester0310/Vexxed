// Tests of the generators, which make creatures while they are on. Needs no game files.
#include "game/generators.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static constexpr char kPuggle[] = "data\\actors\\puggle.atr";

struct Nothing : LevelLinks::Output {
  float floor = -1000;
  void ShowChange(std::size_t) override {}
  void Move(std::size_t) override {}
  void Remove(std::size_t) override {}
  void SetMode(std::size_t, const LinkedLevel::Mode&) override {}
  void StartEffect(const EffectStart&) override {}
  std::optional<Bump> FindBump(std::size_t, const Vector& from, const Vector& way, float radius) override {
    const float low = from[1] - radius - floor;
    if (way[1] >= 0 || low + way[1] > 0)
      return std::nullopt;
    return Bump{std::max(low, 0.0f) / -way[1], {0, 1, 0}, 0};
  }
};

struct Scene {
  LinkedLevel level;
  std::unique_ptr<LevelLinks> links;
  std::unique_ptr<Generators> generators;
  Nothing output;
  Vector vexx{};
  Generators::Camera camera;
  std::vector<std::size_t> made;
  std::vector<Vector> places;

  LinkedLevel::Object& Add(const std::string& file) {
    auto type = std::make_shared<LinkedLevel::Type>();
    type->file = file;
    auto& object = level.objects.emplace_back();
    object.type = type;
    return object;
  }
  explicit Scene(Parts settings, int spares = 4) {
    Add("level.atr");
    auto& generator = Add("generator.atr");
    settings.push_back(Words("g_a1", "$/Data/Actors\\Puggle.atr"));
    generator.generator.emplace().Apply(Group("actor_variables", std::move(settings)));
    generator.position = {10, 0, 0};
    for (int i = 0; i < spares; ++i)
      Add(kPuggle).isSpare = true;
    links = std::make_unique<LevelLinks>(level);
    generators = std::make_unique<Generators>(level);
  }
  void Run(float seconds) {
    constexpr float kStep = 1.0f / 60;
    for (int i = 0; i < static_cast<int>(std::lround(seconds / kStep)); ++i) {
      links->Update(kStep, nullptr, 0.5f, output);
      generators->Update(kStep, *links, vexx, camera, [&](std::size_t maker, const std::string& file, const Vector& place) {
        CHECK(maker == 1 && file == kPuggle);
        made.push_back(links->Spawn(file, place, output));
        places.push_back(place);
        return made.back();
      });
    }
  }
};

static void TestSettings() {
  GeneratorSettings settings;
  settings.Apply(Group("actor_variables", {Words("g_a1", "$/Data/Actors/creatures\\puggle\\Puggle.atr"), Value("g_n1", 6), Value("g_t", 0.25), Value("g_x", 10), Value("au_d", 60)}));
  CHECK(settings.file == "data\\actors\\creatures\\puggle\\puggle.atr");
  CHECK(settings.mostAlive == 6 && settings.every == 0.25f && settings.range[0] == 10 && settings.reach == 60);
  CHECK(settings.CountSpares() == 6);
  settings.Apply(Group("actor_variables", {Value("g_m1", 2)}));
  CHECK(settings.CountSpares() == 2 && settings.mostAlive == 6);
  CHECK(GeneratorSettings().CountSpares() == 0);
  // Only a limit for all that it ever makes: all of them may live at once, so it needs that many.
  GeneratorSettings total;
  total.Apply(Group("actor_variables", {Words("g_a1", "$/Data/Actors/creatures\\puggle\\Puggle.atr"), Value("g_m1", 20)}));
  CHECK(total.mostAlive == 0 && total.CountSpares() == 20);
}

static void TestMostAlive() {
  Scene scene({Value("g_n1", 2), Value("g_t", 1)});
  scene.Run(0.1f);
  CHECK(scene.made.empty()); // the first one comes after 0.2 seconds
  scene.Run(0.2f);
  CHECK(scene.made.size() == 1);
  scene.Run(0.8f);
  CHECK(scene.made.size() == 1);
  scene.Run(5);
  CHECK(scene.made.size() == 2);
  scene.links->RemoveCreature(scene.made[0], scene.output); // one dies, and the next comes at once
  scene.Run(0.3f);
  CHECK(scene.made.size() == 3);
  for (const Vector& place : scene.places)
    CHECK(Length(place - Vector{10, 0, 0}) < 0.87f); // within its own size
}

static void TestMostMade() {
  Scene scene({Value("g_n1", 1), Value("g_m1", 3), Value("g_t", 0.1)});
  for (int i = 0; i < 6; ++i) {
    scene.Run(1);
    if (!scene.made.empty())
      scene.links->RemoveCreature(scene.made.back(), scene.output);
  }
  CHECK(scene.made.size() == 3);
}

static void TestNoSpareLeft() {
  Scene scene({Value("g_n1", 4), Value("g_t", 0.1)}, 2);
  scene.Run(3);
  CHECK(scene.made.size() == 2 && scene.made[0] != scene.made[1]); // none that is alive disappears for a new one
}

static void TestTurnedOff() {
  Scene scene({Value("g_n1", 4), Value("g_t", 0.1)});
  scene.level.objects[1].isOn = false;
  scene.links = std::make_unique<LevelLinks>(scene.level);
  scene.Run(2);
  CHECK(scene.made.empty());
}

static void TestDistances() {
  Scene far({Value("g_n1", 4), Value("g_t", 0.1), Value("au_d", 60)});
  far.vexx = {-55, 0, 0};
  far.Run(1);
  CHECK(far.made.empty());
  far.vexx = {-45, 0, 0};
  far.Run(1);
  CHECK(!far.made.empty());

  Scene near({Value("g_n1", 4), Value("g_t", 0.1), Value("g_d", 5)});
  near.camera.position = {10, 4, 0};
  near.Run(1);
  CHECK(near.made.empty());
  near.camera.position = {10, 6, 0};
  near.Run(1);
  CHECK(!near.made.empty());
}

static void TestLooks() {
  bool isSeen = true;
  for (const int flags : {1, 2}) {
    Scene scene({Value("g_n1", 4), Value("g_t", 0.1), Value("g_f", flags)});
    scene.camera.sees = [&](const Vector&, float) { return isSeen; };
    isSeen = flags == 1;
    scene.Run(1);
    CHECK(scene.made.empty());
    isSeen = !isSeen;
    scene.Run(1);
    CHECK(!scene.made.empty());
  }
}

static void TestRange() {
  Scene scene({Value("g_n1", 64), Value("g_t", 0.05), Value("g_x", 10), Value("g_y", -1)}, 64);
  scene.Run(6);
  float least = 100, most = -100;
  for (const Vector& place : scene.places) {
    CHECK(place[1] == 0 && std::fabs(place[2]) <= 0.5f);
    least = std::min(least, place[0]);
    most = std::max(most, place[0]);
  }
  CHECK(least >= 5 && least < 7 && most <= 15 && most > 13);
}

static void TestSnowball() {
  Scene scene({Value("g_n1", 1), Value("g_t", 1)}, 0);
  auto& ball = scene.Add(kPuggle);
  auto type = std::make_shared<LinkedLevel::Type>(*ball.type);
  type->gravity = 1;
  type->fallRadius = 0.5f;
  type->elasticity = 0.2f;
  type->friction = 1;
  ball.type = type;
  ball.isSpare = true;
  scene.links = std::make_unique<LevelLinks>(scene.level);
  scene.generators = std::make_unique<Generators>(scene.level); // the objects have moved in memory
  scene.output.floor = 0;
  scene.Run(0.1f);
  const std::size_t object = scene.links->Spawn(kPuggle, {0, 5, 0}, scene.output, {3, 0, 0});
  float highestAfter = 0;
  bool hasLanded = false;
  for (int i = 0; i < 240; ++i) {
    scene.links->Update(1.0f / 60, nullptr, 0.5f, scene.output);
    const float height = scene.links->Get(object).position[1];
    CHECK(height > 0.49f);
    hasLanded = hasLanded || height < 0.55f;
    if (hasLanded)
      highestAfter = std::max(highestAfter, height);
  }
  CHECK(hasLanded && highestAfter < 0.8f); // it hardly jumps
  const LevelLinks::State& state = scene.links->Get(object);
  CHECK(state.position[0] > 3 && state.position[0] < 5 && std::fabs(state.speed[0]) < 0.01f); // it slides, and then lies still
}

static void TestReplaceRecord() {
  Scene scene({Value("g_n1", 1), Value("g_t", 0.1)}, 2);
  scene.Run(0.3f);
  CHECK(scene.made.size() == 1);
  const std::size_t original = scene.made[0];
  const std::size_t replacement = original == 2 ? 3 : 2;
  scene.generators->ReplaceRecord(original, replacement);
  // Replacement is still spare/removed, so removing original doesn't double-count; when replacement is spawned, generator respects mostAlive=1.
  scene.links->Spawn(kPuggle, {10, 0, 0}, scene.output);
  scene.links->RemoveCreature(original, scene.output);
  scene.Run(0.5f);
  CHECK(scene.made.size() == 1); // replacement keeps the live slot occupied
}

int main() {
  TestSettings();
  TestMostAlive();
  TestMostMade();
  TestNoSpareLeft();
  TestTurnedOff();
  TestDistances();
  TestLooks();
  TestRange();
  TestSnowball();
  TestReplaceRecord();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
