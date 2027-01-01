// Tests of platforms that sink, throw Vexx, and fall, of things that hurt him, and of the shaking picture. Needs no game files.
#include "game/level_links.hpp"
#include "game/level_time.hpp"
#include "game/screen_shake.hpp"
#include "link_builder.hpp"
#include "player/play.hpp"

#include <cmath>
#include <cstdio>
#include <memory>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static PlatformSettings Settings(Parts parts) {
  PlatformSettings settings;
  settings.Apply(Group("actor_variables", std::move(parts)));
  return settings;
}

static void TestSettings() {
  PlatformSettings settings = Settings({Value("sagtype", 1), Value("maxsag", 0.3), Value("sagtime", 0), Value("embarks", 9)});
  CHECK(settings.DoesSomething() && Near(settings.time, 1) && settings.whenEntered == PlatformSettings::Entered::Nothing);
  settings.Apply(Group("actor_variables", {Value("sagtime", 0.5)})); // the object's own come over those of its type
  CHECK(Near(settings.time, 0.5f) && Near(settings.depth, 0.3f) && settings.sinking == PlatformSettings::Sinking::Evenly);
  CHECK(!PlatformSettings{}.DoesSomething());
}

static void TestSinking() {
  const PlatformSettings even = Settings({Value("sagtype", 1), Value("maxsag", 1), Value("sagtime", 1), Value("sagmass", 50), Value("sagrt", 0.5), Value("sagrd", 0.2)});
  Sinker sinker(even);
  sinker.Update(25, 0.25f);
  CHECK(Near(sinker.Depth(), 0.25f) && !sinker.IsDown());
  sinker.Update(25, 1);
  sinker.Update(25, 0.1f);
  CHECK(Near(sinker.Depth(), 0.5f) && !sinker.IsDown()); // too light for the whole way
  sinker.Update(50, 1);
  sinker.Update(50, 0.1f);
  CHECK(Near(sinker.Depth(), 1) && sinker.IsDown());
  sinker.Update(0, 0.1f);
  sinker.Update(0, 0.05f);
  CHECK(Near(sinker.Depth(), 1)); // it waits
  sinker.Update(0, 0.25f);
  CHECK(Near(sinker.Depth(), 0.5f));
  sinker.Update(0, 1);
  sinker.Update(0, 0.1f);
  CHECK(Near(sinker.Depth(), 0) && sinker.IsUp());

  const PlatformSettings faster = Settings({Value("sagtype", 2), Value("maxsag", 1), Value("sagtime", 1)});
  Sinker second(faster);
  second.Update(25, 0.25f);
  second.Update(25, 0.25f);
  CHECK(Near(second.Depth(), 0.1875f));
  second.Update(25, 1);
  second.Update(0, 5);
  CHECK(Near(second.Depth(), 1)); // without a time for the way back it stays down

  const PlatformSettings deeper = Settings({Value("sagtype", 1), Value("maxsag", 1), Value("oversag", 0.5), Value("sagtime", 1)});
  Sinker third(deeper);
  third.Update(25, 1);
  CHECK(Near(third.Depth(), 1.5f));
  for (int i = 0; i < 5; ++i)
    third.Update(25, 1);
  CHECK(Near(third.Depth(), 1) && third.IsDown());

  const PlatformSettings hard = Settings({Value("sagtype", 1), Value("maxsag", 1), Value("sagmins", 6)});
  Sinker fourth(hard);
  fourth.Land(3);
  fourth.Update(25, 0.5f);
  CHECK(Near(fourth.Depth(), 0));
  fourth.Land(7);
  fourth.Update(25, 0.5f);
  CHECK(Near(fourth.Depth(), 0.5f));
}

static TiltSettings TiltOf(Parts parts) {
  TiltSettings settings;
  settings.Apply(Group("actor_variables", std::move(parts)));
  return settings;
}

static void TestTilter() {
  using namespace vector_math;
  CHECK(!TiltOf({Value("spinmaxz", 16)}).Turns());
  const TiltSettings seesaw = TiltOf({Value("spiniz", 10), Value("spinminz", 16), Value("spinmaxz", 16)});
  CHECK(seesaw.Turns());
  Tilter tilter(seesaw);
  Vector degrees{};
  CHECK(tilter.IsAtRest(degrees));
  degrees = degrees + tilter.Update(degrees, {0, 0, 1000}, 1.0f); // inertia 10000
  CHECK(std::fabs(degrees[2] - 5.7296f) < 0.01f && degrees[0] == 0 && !tilter.IsAtRest(degrees));
  for (int i = 0; i < 600; ++i)
    degrees = degrees + tilter.Update(degrees, {0, 0, 1000}, 1 / 60.0f);
  CHECK(degrees[2] > 16 && degrees[2] < 16.5f); // it stops at its end, and stays there without a weight
  tilter.Update(degrees, {}, 1 / 60.0f);
  CHECK(tilter.IsAtRest(degrees));

  // A spring brings it back, and its friction ends the swinging.
  const TiltSettings spring = TiltOf({Value("spinix", 1), Value("spinftx", 0.2), Value("spinstx", 10), Value("spinmaxsx", 20)});
  Tilter second(spring);
  second.Hit(25, {-4, 0, 0}, -10); // he lands where a turn moves the ground down
  CHECK(Near(second.DegreesPerSecond()[0], 81.8512f));
  degrees = {};
  degrees = degrees + second.Update(degrees, {}, 1 / 60.0f);
  CHECK(Near(second.DegreesPerSecond()[0], 20)); // no faster
  for (int i = 0; i < 1200; ++i)
    degrees = degrees + second.Update(degrees, {}, 1 / 60.0f);
  CHECK(std::fabs(degrees[0]) < 2 && std::fabs(second.DegreesPerSecond()[0]) < 0.2f);
}

struct Log : LevelLinks::Output {
  std::vector<VexxOrder> orders;
  int shakes = 0;
  float ground = -1000;
  std::vector<std::pair<float, HarmKind>> hits;
  bool canBeHurt = true;
  float healed = 0;
  bool HurtVexx(std::size_t, float amount, HarmKind kind) override {
    if (canBeHurt)
      hits.push_back({amount, kind});
    return canBeHurt;
  }
  void Heal(float health) override { healed += health; }
  std::vector<std::pair<std::size_t, float>> burns;
  void HurtCreature(std::size_t object, float amount) override { burns.push_back({object, amount}); }
  std::optional<Bump> FindBump(std::size_t, const Vector& from, const Vector& way, float radius) override {
    return from[1] + way[1] - radius < ground ? std::optional(Bump{0, {0, 1, 0}, 0}) : std::nullopt;
  }
  void OrderVexx(const VexxOrder& order) override { orders.push_back(order); }
  void Direct(std::size_t, const LinkEvent& event) override { shakes += event.kind == EventKind::ScreenShake; }
};

struct Scene {
  LinkedLevel level;
  LevelLinks::Visitor vexx;
  Log log;
  std::unique_ptr<LevelLinks> links;

  explicit Scene(Parts settings, Parts own = {}) {
    LinkedLevel::Type type;
    type.kinds = 257;
    for (int i = 0; i < 3; ++i) {
      LinkedLevel::Object& object = level.objects.emplace_back();
      object.type = std::make_shared<LinkedLevel::Type>(type);
      object.id = static_cast<std::uint32_t>(i);
      object.name = i == 2 ? "Vexx" : "";
      object.place = PlaceObject({}, {}, {1, 1, 1});
    }
    level.objects[1].platform = Settings(std::move(settings));
    level.objects[1].platform.size = {2, 1, 2};
    level.objects[1].links = ReadLinks(Group("actor", std::move(own)));
    vexx.object = 2;
    vexx.middle = {0, 5, 0};
    links = std::make_unique<LevelLinks>(level);
  }
  void Step(bool isOn, int times = 1, float seconds = 0.1f) {
    vexx.ground = isOn ? 1 : LevelLinks::kNone;
    for (int i = 0; i < times; ++i)
      links->Update(seconds, &vexx, 0.5f, log);
  }
  const LevelLinks::State& Get() const { return links->Get(1); }
};

// A creature weighs a platform down as he does, and both together do it more.
static void TestRiders() {
  const auto depth = [](bool isVexx, bool isCreature) {
    Scene scene({Value("sagtype", 1), Value("maxsag", 1), Value("sagtime", 1), Value("sagmass", 100), Value("sagrt", 0.5), Value("sagrd", 0.2)});
    auto type = std::make_shared<LinkedLevel::Type>(*scene.level.objects[0].type);
    type->mass = 50;
    scene.level.objects[0].type = type;
    scene.links = std::make_unique<LevelLinks>(scene.level);
    if (isCreature)
      scene.links->SetRiders({{0, 1, {0, 1, 0}}});
    scene.Step(isVexx, 40);
    return -scene.Get().position[1];
  };
  CHECK(Near(depth(false, false), 0) && Near(depth(true, false), 0.25f) && Near(depth(false, true), 0.5f) && Near(depth(true, true), 0.75f));
}

// A seesaw goes down on the side where he stands, whichever way it looks.
static void TestSeesaw() {
  Scene scene({});
  scene.links.reset();
  scene.level.objects[1].tilt = TiltOf({Value("spiniz", 10), Value("spinminz", 16), Value("spinmaxz", 16)});
  scene.level.objects[1].degrees = {0, 90, 0};
  scene.level.objects[1].place = PlaceObject({}, {0, 90, 0}, {1, 1, 1});
  scene.links = std::make_unique<LevelLinks>(scene.level);
  CHECK(LevelLinks::FeelsTouch(scene.level.objects[1]));
  scene.vexx.middle = {0, 0.5f, 5};
  scene.Step(false, 5);
  CHECK(scene.Get().place == scene.level.objects[1].place);
  scene.Step(true, 60, 1 / 60.0f);
  const float there = Transform(scene.Get().place, {-5, 0, 0})[1], other = Transform(scene.Get().place, {5, 0, 0})[1];
  CHECK(Transform(scene.Get().place, {-5, 0, 0})[2] > 4 && there < -0.1f && Near(there, -other));
}

// The steam vents: he makes the plate sink, and at its lowest point it throws him up.
static void TestBouncer() {
  Scene scene({Value("sagtype", 1), Value("maxsag", 0.3), Value("sagtime", 0.5), Value("sagrt", 0.1)},
              {LinkOf(Cause("Platform", {Value("c", 1)}),
                      {Event("Screen shake", {Value("targetid", 1)}),
                       Event("Force impulse", {Value("targetid", 1), Value("es", 2), Value("frcx", 0), Value("frcy", 23), Value("frcz", 0),
                                               Value("types", 8), Value("cntr", 1), Value("edge", 1), Value("vdir", 1)})})});
  scene.Step(false);
  CHECK(LevelLinks::FeelsTouch(scene.level.objects[1]) && Near(scene.Get().position[1], 0));
  scene.Step(true, 3);
  CHECK(Near(scene.Get().position[1], -0.18f) && scene.log.orders.empty());
  scene.Step(true, 4);
  CHECK(Near(scene.Get().position[1], -0.3f) && scene.log.orders.size() == 1 && scene.log.shakes == 1);
  if (!scene.log.orders.empty())
    CHECK(Near(scene.log.orders[0].push[1], 23) && Near(scene.log.orders[0].push[0], 0));
  scene.Step(false, 5);
  CHECK(Near(scene.Get().position[1], 0));
  scene.Step(true, 7);
  CHECK(scene.log.orders.size() == 2); // again
}

// It falls when he steps on it, and is back later, but not while he is at its place.
static void TestFalling() {
  Scene scene({Value("embarks", 3), Value("embarkdelay", 0.35), Value("disembarks", 5), Value("disembarkdelay", 1), Value("gravity", 1)});
  scene.Step(true, 3);
  CHECK(Near(scene.Get().position[1], 0));
  scene.Step(true, 7);
  CHECK(scene.Get().position[1] < -0.5f && scene.Get().IsSolid());
  scene.vexx.middle = {0, 0.2f, 0};
  scene.Step(false, 15);
  CHECK(scene.Get().position[1] < -5);
  scene.vexx.middle = {0, 5, 0};
  scene.Step(false, 2);
  CHECK(Near(scene.Get().position[1], 0));
  scene.Step(false, 5);
  CHECK(Near(scene.Get().position[1], 0));
  scene.log.ground = -3;
  scene.Step(true, 30);
  CHECK(scene.Get().position[1] < -1 && scene.Get().position[1] > -3); // it lies on the ground

  // The event "Reset" brings a fallen one back and holds it again (CActor::Reset): it must not go on falling from its place.
  Scene again({Value("embarks", 3), Value("embarkdelay", 0.35), Value("gravity", 1)}, {LinkOf(Cause("Setup"), {Event("Reset", {Value("ed", 2)})})});
  again.Step(true, 15);
  CHECK(again.Get().position[1] < -1);
  again.vexx.middle = {0, 50, 0};
  again.Step(false, 6);
  CHECK(Near(again.Get().position[1], 0));
  again.Step(false, 10);
  CHECK(Near(again.Get().position[1], 0));
}

// "Stop" and "go" as answers turn the object off and on, as the events do (CPlatformBehaviour::DoEmbarkationResponse calls
// CActor::TurnOff and TurnOn), and its links hear of it.
static void TestSwitchedByRiders() {
  Scene scene({Value("embarks", 2), Value("embarkdelay", 0.1), Value("disembarks", 2), Value("disembarkdelay", 0.1)},
              {LinkOf(Cause("Turned off"), {Event("Hide")}), LinkOf(Cause("Turned on"), {Event("Unhide")})});
  scene.Step(false, 3);
  CHECK(scene.Get().isOn && scene.Get().IsActive());
  scene.Step(true, 5);
  CHECK(!scene.Get().isOn && !scene.Get().IsActive());
  scene.Step(false, 5);
  CHECK(scene.Get().isOn && scene.Get().IsActive());
}

// A box of flames: it hurts at once, and then again after its pause. Something solid hurts when he touches it.
static void TestHarm() {
  Scene scene({});
  scene.links.reset();
  auto type = std::make_shared<LinkedLevel::Type>();
  type->code = "BoxRegion";
  scene.level.objects[0].type = type;
  scene.level.objects[0].place = PlaceObject({0, 0, 0}, {}, {2, 2, 2});
  scene.level.objects[0].harm.Apply(Group("actor_variables", {Value("ad_ty", 8), Value("ad_td", 1), Value("ad_rt", 1), Value("ad_dk", 7)}));
  scene.level.objects[1].harm.Apply(Group("actor_variables", {Value("ad_ty", 40), Value("ad_td", 2)}));
  CHECK(LevelLinks::FeelsTouch(scene.level.objects[1]));
  scene.links = std::make_unique<LevelLinks>(scene.level);
  auto& hits = scene.log.hits;
  scene.Step(false, 3);
  CHECK(hits.empty());
  scene.vexx.middle = {0, 0, 0};
  scene.Step(false, 5);
  CHECK(hits.size() == 1 && Near(hits[0].first, 1) && hits[0].second == HarmKind::Fire);
  scene.Step(false, 10);
  CHECK(hits.size() == 2);
  scene.vexx.middle = {0, 5, 0};
  scene.Step(false, 15);
  scene.log.canBeHurt = false;
  scene.vexx.middle = {0, 0, 0};
  scene.Step(false, 3);
  CHECK(hits.size() == 2);
  scene.log.canBeHurt = true; // then it does not wait for its pause
  scene.Step(false);
  CHECK(hits.size() == 3);
  scene.vexx.middle = {0, 5, 0};
  scene.vexx.touches = {{1, 1}};
  scene.Step(false);
  CHECK(hits.size() == 4 && Near(hits[3].first, 2) && hits[3].second == HarmKind::Usual);

  HarmSettings heals;
  heals.Apply(Group("actor_variables", {Value("ad_ty", 8), Value("ad_td", -3), Value("ad_dk", 99)}));
  CHECK(heals.HurtsVexx() && heals.kind == HarmKind::Usual && !HarmSettings{}.HurtsVexx());
}

// The setting 2 says whether something solid hurts, and the setting 1 whether it throws; "turned off" says nothing about it
// (CActor::HandleCollisionToActor asks HasPublicSetting, never whether the actor is on).
static void TestSettingsOfHarmAndBounce() {
  const auto heard = [](const char* name, TextPart event) { return LinkOf(Cause("Name", {Words("name", name)}), {std::move(event)}); };
  const auto set = [](const char* which, int bits) { return Event("Set", {Value(which, bits)}); };
  Scene scene({}, {heard("off", Event("Turn off")), heard("no harm", set("off", 2)), heard("harm", set("on", 2)), heard("no bounce", set("off", 1))});
  scene.links.reset();
  scene.level.objects[1].harm.Apply(Group("actor_variables", {Value("ad_ty", 8), Value("ad_td", 2)}));
  scene.level.objects[1].bounce.Apply(Group("actor_variables", {Value("bo_s", 10)}));
  scene.links = std::make_unique<LevelLinks>(scene.level);
  const auto tell = [&](const char* name) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::Name;
    trigger.name = name;
    scene.links->Tell(1, trigger, scene.log);
  };
  auto& hits = scene.log.hits;
  scene.vexx.touches = {{1, 1}};
  scene.Step(false);
  CHECK(hits.size() == 1);
  tell("off");
  scene.Step(false, 20);
  CHECK(!scene.Get().isOn && hits.size() > 1); // it still hurts
  tell("no harm");
  scene.Step(false, 3);
  const auto before = hits.size();
  scene.Step(false, 20);
  CHECK(hits.size() == before);
  tell("harm");
  scene.Step(false, 20);
  CHECK(hits.size() > before);

  // A type can begin without it: A_SOFF.
  Scene other({});
  other.links.reset();
  other.level.objects[1].harm.Apply(Group("actor_variables", {Value("ad_ty", 8), Value("ad_td", 2)}));
  other.level.objects[1].harms = false;
  other.links = std::make_unique<LevelLinks>(other.level);
  other.vexx.touches = {{1, 1}};
  other.Step(false, 20);
  CHECK(other.log.hits.empty());
}

// A ball of fire has no surface, only a ball in its file. It moves, and grows with its object.
// A region that hurts creatures, once a second. The first has nothing against Vexx, who is in it, too.
static void TestHarmOfCreatures() {
  for (const int targets : {32, 40}) {
    Scene scene({});
    scene.links.reset();
    LinkedLevel::Type region, creature;
    region.code = "BoxRegion";
    creature.kinds = 32;
    creature.creature.emplace();
    scene.level.objects[0].type = std::make_shared<LinkedLevel::Type>(region);
    scene.level.objects[0].scale = {4, 4, 4};
    scene.level.objects[0].place = PlaceObject({}, {}, {4, 4, 4});
    scene.level.objects[0].harm.Apply(Group("actor_variables", {Value("ad_ty", targets), Value("ad_td", 3), Value("ad_rt", 1)}));
    scene.level.objects[1].type = std::make_shared<LinkedLevel::Type>(creature);
    scene.vexx.middle = targets == 32 ? Vector{0, 0, 0} : Vector{0, 50, 0};
    scene.links = std::make_unique<LevelLinks>(scene.level);
    scene.Step(false, 15);
    CHECK(scene.log.burns.size() == 2 && scene.log.burns[0] == std::pair(std::size_t{1}, 3.0f));
    CHECK(scene.log.hits.empty());
  }
}

static void TestHarmOfBalls() {
  Scene scene({});
  scene.links.reset();
  auto type = std::make_shared<LinkedLevel::Type>();
  type->code = "Actor";
  type->touchBalls = {{{0, 1, 0}, 0.5f}};
  scene.level.objects[0].type = type;
  scene.level.objects[0].place = PlaceObject({10, 0, 0}, {}, {2, 2, 2});
  scene.level.objects[0].scale = {2, 2, 2};
  scene.level.objects[0].harm.Apply(Group("actor_variables", {Value("ad_ty", 8), Value("ad_td", 1), Value("ad_dk", 7)}));
  scene.links = std::make_unique<LevelLinks>(scene.level);
  scene.vexx.middle = {10, 4, 0};
  scene.Step(false, 3);
  CHECK(scene.log.hits.empty());
  scene.vexx.middle = {11, 2, 0};
  scene.Step(false);
  CHECK(scene.log.hits.size() == 1 && scene.log.hits[0].second == HarmKind::Fire);
}

// What the kinds do with him
static void TestKindsOfHarm() {
  const VexxSettings settings;
  const auto chance = [] { return 0.5f; };
  Vexx vexx;
  vexx.onGround = true;
  // Only the touch of a creature makes him flinch. What else hurts him takes health and no more.
  const float before = vexx.health;
  const Vexx::Action stays = vexx.action;
  CHECK(vexx.Harm(settings, {1, 0, 0}, 1, HarmKind::Usual, chance) && vexx.action == stays && Near(vexx.health, before - 1));
  Vexx touched;
  touched.onGround = true;
  touched.Hurt(settings, {1, 0, 0}, 1);
  CHECK(touched.action == Vexx::Action::FlinchBackwards);
  CHECK(!vexx.Harm(settings, {}, 1, HarmKind::Fire, chance)); // just after a hit he is safe
  CHECK(vexx.Harm(settings, {}, 1000, HarmKind::Crushed, chance) && vexx.action == Vexx::Action::DieSquashed);
  CHECK(!vexx.Harm(settings, {}, 1000, HarmKind::Fall, chance));

  Vexx burning;
  const float health = burning.health;
  burning.onGround = true;
  CHECK(burning.Harm(settings, {}, 1, HarmKind::Fire, chance) && burning.action == Vexx::Action::Burn);
  CHECK(Near(burning.health, health - 1) && burning.velocity[1] == 13 && !burning.onGround);
  // Fire leaves him safe for half a second only (the mode `burned`), so a wide fire burns him again and again.
  CHECK(burning.UnhurtableFor() > 0 && burning.UnhurtableFor() <= 0.5f);
  // What hurt him, and what is left: his own links hear it as the cause `Damaged`.
  const auto taken = burning.TakeDamaged();
  CHECK(taken && taken->kind == HarmKind::Fire && Near(taken->health, health - 1) && !burning.TakeDamaged());
  CHECK(vexx.TakeDamaged().has_value() && vexx.TakeDamaged() == std::nullopt);

  // Who dies of a shock is shocked first, and dies when that is over.
  const SolidWorld nothing;
  Vexx shocked;
  shocked.onGround = true;
  CHECK(shocked.Harm(settings, {}, 1000, HarmKind::Shock, chance) && shocked.action == Vexx::Action::Shocked && shocked.health <= 0 && !shocked.IsDying());
  CHECK(!shocked.Harm(settings, {}, 1, HarmKind::Usual, chance));
  for (int i = 0; i < 60; ++i)
    shocked.Step(settings, nothing, {}, 0);
  CHECK(shocked.action == Vexx::Action::Shocked);
  for (int i = 0; i < 45; ++i)
    shocked.Step(settings, nothing, {}, 0);
  CHECK(shocked.IsDying());
  // In the level podling_garden a shock also gets through the moment after a hit.
  CHECK(ShockAlwaysHurtsIn("Data\\Levels\\World1\\Podling_Garden\\podling_garden.atr") && !ShockAlwaysHurtsIn("data/levels/world2/final/dragonsreach/dragonsreach.atr"));
  for (const bool always : {false, true}) {
    Vexx hit;
    hit.onGround = true;
    hit.shockAlwaysHurts = always;
    hit.Hurt(settings, {1, 0, 0}, 1);
    CHECK(hit.UnhurtableFor() > 0 && hit.Harm(settings, {}, 1, HarmKind::Shock, chance) == always);
  }

  Vexx falling;
  falling.position = {0, 5, 0};
  falling.velocity = {3, -9, 0};
  CHECK(falling.Harm(settings, {}, 1000, HarmKind::Fall, chance) && falling.IsDying() && falling.velocity == Vector({3, -9, 0}));
  const SolidWorld world;
  for (int i = 0; i < 170 && !falling.hasDied; ++i)
    falling.Step(settings, world, {}, 0);
  CHECK(!falling.hasDied && falling.fadesOut); // the picture gets black for 2 of the 3 seconds
  for (int i = 0; i < 15; ++i)
    falling.Step(settings, world, {}, 0);
  CHECK(falling.hasDied && falling.position[1] < 0 && Near(falling.CameraTarget()[1], 5));
}

static void TestShaking() {
  const auto start = [](ScreenShakes& shakes, Parts parts) {
    const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("Screen shake", std::move(parts))})}));
    shakes.Start(links.All()[0].events[0].parameters, {}, [](float, float high) { return high; });
  };
  const auto random = [](float, float high) { return high; };
  ScreenShakes shakes;
  CHECK(shakes.IsEmpty());
  start(shakes, {Value("shaketype", 1), Value("shakedirections", 2), Value("time", 2), Value("magnitude", 0.4), Value("freq", 1)});
  CHECK(Near(shakes.Update(1, {}, random).up, 0.1f)); // cos(0) / 4 * 0.4
  CHECK(Near(shakes.Update(0.5f, {}, random).up, 0.05f)); // it gets weaker
  shakes.Update(1, {}, random);
  shakes.Update(1, {}, random);
  CHECK(shakes.IsEmpty());
  start(shakes, {Value("shakedirections", 1), Value("time", -1), Value("radius", 10), Value("magnitude", 1)});
  CHECK(Near(shakes.Update(1 / 60.0f, {}, random).right, 0.1f));
  CHECK(Near(shakes.Update(1 / 60.0f, {20, 0, 0}, random).right, 0)); // too far away
  for (int i = 0; i < 100; ++i)
    CHECK(std::fabs(shakes.Update(1 / 60.0f, {}, random).right) <= 0.61f);
}

static void TestLevelTime() {
  const auto start = [](LevelTime& time, Parts parts) {
    const LinkSet links = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("TimeWarp", std::move(parts))})}));
    time.Start(links.All()[0].events[0].parameters);
  };
  LevelTime time;
  CHECK(Near(time.Advance(0.5f), 0.5f) && !time.IsChanged());
  start(time, {Value("d", 1), Value("c", 1), Value("o", 0.1)});
  CHECK(Near(time.Advance(0.5f), 0.05f) && Near(time.ForCameras(), 0.5f) && time.IsChanged() && Near(time.Lost(), 0.45f));
  time.Advance(0.5f); // the second is over, by the real time
  CHECK(!time.IsChanged() && Near(time.Advance(0.5f), 0.5f) && Near(time.Lost(), 0.9f));
  start(time, {Value("d", -1), Value("o", 0.5)}); // until the next one
  for (int i = 0; i < 100; ++i)
    time.Advance(1);
  CHECK(Near(time.Advance(1), 0.5f));
  start(time, {Value("c", 1), Value("o", 1)});
  CHECK(Near(time.Advance(1), 1));
}

static void TestRopeBridge() {
  RopeSettings settings;
  settings.Apply(Group("actor_variables", {Value("springtension", 5), Value("damping", 0.5), Value("objectmassscale", 0.7), Value("scaletime", 2),
                                           Value("defdamp", 0.5), Value("defmass", 1), Value("gforce", 1)}));
  settings.Apply(Group("actor_variables", {Value("springtension", 15), Value("objectmassscale", 1.5)}));
  RopeBridge bridge(settings);
  for (const int order : {3, 0, 4, 1, 2}) // they join as they come
    bridge.Join({static_cast<std::size_t>(10 + order), order, order % 4 == 0 ? 0.0f : -1.0f, -1, {0, 5, -3.0f * static_cast<float>(order)}});
  const auto wait = [&](std::size_t ground) {
    for (int i = 0; i < 1200; ++i)
      bridge.Update(1 / 60.0f, {&ground, 1});
  };
  const auto height = [&](std::size_t plank) { return bridge.Planks()[plank].position[1]; };
  wait(99);
  CHECK(bridge.Planks()[2].object == 12 && Near(height(0), 5) && Near(height(4), 5)); // the ends stay
  const float empty = height(2);
  CHECK(empty < 4.99f && empty > 3 && std::fabs(height(1) - height(3)) < 0.01f && height(1) > empty);
  CHECK(bridge.Degrees(0)[0] > 0 && std::fabs(bridge.Degrees(2)[0]) < 0.1f && Near(std::fabs(bridge.Degrees(2)[1]), 180));
  wait(12);
  CHECK(height(2) < empty - 0.1f && Near(height(0), 5));
  const float middle = height(2);
  wait(11);
  CHECK(height(1) < height(3) && height(2) > middle);
  wait(99);
  CHECK(std::fabs(height(2) - empty) < 0.01f); // it comes back
}

// A pillow adds speed, a drum gives back more than it gets, a belt carries, and a pendulum knocks him away.
static void TestBounces() {
  const auto bounce = [](Parts parts) {
    BounceSettings settings;
    settings.Apply(Group("actor_variables", std::move(parts)));
    return settings;
  };
  const auto touch = [](const BounceSettings& settings, const Vector& fall, const Vector& now) {
    Scene scene({});
    scene.level.objects[1].bounce = settings;
    scene.links = std::make_unique<LevelLinks>(scene.level);
    CHECK(LevelLinks::FeelsTouch(scene.level.objects[1]));
    scene.vexx.velocity = fall;
    scene.Step(false);
    CHECK(scene.log.orders.empty());
    scene.vexx.velocity = now;
    scene.vexx.touches = {{1, 0}};
    scene.vexx.middle = {0, 0, 2};
    scene.Step(true);
    return scene.log.orders.empty() ? LevelLinks::Output::VexxOrder{} : scene.log.orders[0];
  };
  CHECK(!bounce({Value("bouncey", 30)}).PushesVexx() && !bounce({Value("bouncekind", 2), Value("bouncees", 16)}).PushesVexx());
  const Parts same = {Value("bouncekind", 2), Value("bouncerelativeto", 1), Value("bounceadjustx", 1), Value("bounceadjustz", 1), Value("bouncenk", 1)};
  Parts parts = same;
  parts.push_back(Value("bounceadjusty", 1));
  parts.push_back(Value("bouncey", 30));
  const BounceSettings pillow = bounce(parts);
  CHECK(Near(touch(pillow, {0, -10, 0}, {3, 0, 0}).push[1], 20) && Near(touch(pillow, {0, -10, 0}, {3, 0, 0}).push[0], 0));
  CHECK(Near(touch(pillow, {}, {}).push[1], 30));
  CHECK(touch(pillow, {}, {0, 5, 0}).IsEmpty()); // he jumps off
  parts = same;
  parts.push_back(Value("bounceadjusty", -1.2));
  parts.push_back(Value("bouncemaxspeedy", 20));
  const BounceSettings drum = bounce(parts);
  CHECK(Near(touch(drum, {0, -10, 0}, {}).push[1], 12) && Near(touch(drum, {0, -19, 0}, {}).push[1], 20));
  CHECK(touch(drum, {}, {}).IsEmpty()); // he stands on it
  const auto belt = touch(bounce({Value("bouncekind", 1), Value("bouncerelativeto", 1), Value("bouncez", -3)}), {}, {});
  CHECK(Near(belt.carry[2], -3) && belt.push == Vector{} && belt.lockTime == 0);
  const auto pendulum = touch(bounce({Value("bouncekind", 2), Value("bouncerelativeto", 4), Value("bouncey", 10), Value("bouncez", 30), Value("bouncenk", 2), Value("bouncenp", 3)}), {}, {1, 0, 0});
  CHECK(pendulum.knock && pendulum.push == Vector{} && Near((*pendulum.knock)[0], 0) && Near((*pendulum.knock)[1], 10) && Near((*pendulum.knock)[2], 30) && Near(pendulum.lockTime, 3));
}

// Bouncer_Top: who steps on it stands still, or keeps a part of his speed.
static void TestStop() {
  const auto change = [](int channel, int way, double value) {
    return Event("ChCh", {Value("targetid", 1), Value("es", 2), Value("tach", channel), Value("app", way), Value("v", value)});
  };
  Scene scene({}, {LinkOf(Cause("Embarked by", {Value("types", 8)}), {change(18, 0, 0), change(20, 2, 0.7)})});
  scene.vexx.velocity = {3, -1, 5};
  scene.Step(false);
  CHECK(scene.log.orders.empty());
  scene.Step(true);
  CHECK(scene.log.orders.size() == 1);
  if (scene.log.orders.empty())
    return;
  const auto& speed = scene.log.orders[0].worldSpeed;
  CHECK(speed[0] == 0.0f && !speed[1] && speed[2] && Near(*speed[2], 3.5f));
}

// A wheel turns, its rod takes a second wheel along, and that one pushes a piston.
static void TestRods() {
  using namespace vector_math;
  LinkedLevel level;
  const auto add = [&](const Vector& position, const Vector& degrees, std::vector<Vector> points, std::vector<vexxed::TextPart> events) -> LinkedLevel::Object& {
    LinkedLevel::Type type;
    for (std::size_t i = 0; i < points.size(); ++i)
      type.hotPoints.push_back({.name = i == 0 ? "A" : "B", .position = points[i]});
    LinkedLevel::Object& object = level.objects.emplace_back();
    object.type = std::make_shared<LinkedLevel::Type>(type);
    object.id = static_cast<std::uint32_t>(level.objects.size());
    object.position = position;
    object.degrees = degrees;
    object.scale = {1, 1, 1};
    object.place = PlaceObject(position, degrees, {1, 1, 1});
    if (!events.empty())
      object.links = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), std::move(events))}));
    return object;
  };
  const auto connect = [](int to, int type, const char* own, const char* other) {
    return Event("MachConn", {Value("targetid", to), Value("type", type), Words("shp", own), Words("thp", other)});
  };
  // All wheels lie flat: they turn around the vertical axis. The rods point to smaller z.
  add({0, 0, 0}, {0, 0, 0}, {{1, 0, 0}}, {connect(2, 3, "A", "A")}).spin = {0, 90, 0};
  add({1, 0, 0}, {0, 0, 0}, {{0, 0, 0}, {0, 0, -10}}, {connect(3, 4, "B", "A")});
  add({0, 0, -10}, {0, 0, 0}, {{1, 0, 0}}, {});
  Log log;
  LevelLinks links(level);
  float worst = 0, turned = 0;
  for (int i = 0; i < 120; ++i) { // half a turn
    links.Update(1 / 60.0f, nullptr, 0.5f, log);
    const Vector a = Transform(links.Get(1).place, {0, 0, 0}), b = Transform(links.Get(0).place, {1, 0, 0});
    worst = std::max(worst, Length(a - b));
    turned += std::fabs(std::remainder(links.Get(0).degrees[1] - links.Get(2).degrees[1], 360.0f)) > 0.1f;
  }
  CHECK(worst < 0.001f && turned == 0);
  CHECK(std::fabs(std::remainder(links.Get(2).degrees[1] - 180, 360.0f)) < 2);

  // Without the turning alike: the nearer one of the two points at the right distance
  const auto pin = PlacePin({0, 0, 5}, {1, 0, 1}, 4.5f, false, {0, 0, -5});
  CHECK(pin && std::fabs(Length(*pin) - std::sqrt(2.0f)) < 0.001f && std::fabs(Length(*pin - Vector{0, 0, 5}) - 4.5f) < 0.001f && (*pin)[0] > 0);
}

// What is solid turns around its own axes.
static void TestSpin() {
  using namespace vector_math;
  LinkedLevel level;
  LinkedLevel::Object& object = level.objects.emplace_back();
  object.type = std::make_shared<LinkedLevel::Type>();
  object.degrees = {-90, 0, 0};
  object.spin = {0, 90, 0};
  object.place = PlaceObject({}, object.degrees, {1, 1, 1});
  Log log;
  LevelLinks links(level);
  const Vector before = Rotate(links.Get(0).place, {0, 1, 0});
  for (int i = 0; i < 60; ++i)
    links.Update(1 / 60.0f, nullptr, 0.5f, log);
  CHECK(Length(Rotate(links.Get(0).place, {0, 1, 0}) - before) < 0.001f);
  CHECK(Length(Rotate(links.Get(0).place, {1, 0, 0}) - Rotate(object.place, {0, 0, -1})) < 0.01f);
}

// A boulder is driven along its path, bounces on the ground on the way, and begins again at the end.
static void TestSlide() {
  LinkedLevel level;
  LinkedLevel::Type type;
  type.gravity = 1.5f;
  type.elasticity = 0.6f;
  type.friction = 1;
  type.fallRadius = 1;
  LinkedLevel::Object& boulder = level.objects.emplace_back();
  boulder.type = std::make_shared<LinkedLevel::Type>(type);
  boulder.position = {0, 5, 0};
  boulder.place = PlaceObject(boulder.position, {}, {1, 1, 1});
  boulder.slide = {7, 8, true};
  LevelPath::Point from, to;
  from.position = {0, 5, 0};
  to.position = {20, 5, 0}; // higher than the boulder will be: that does not matter
  to.duration = 1;
  level.paths.push_back(LevelPath("", 7, LevelPath::Type::Once, true, false, {from, to}));
  Log log;
  log.ground = 0;
  LevelLinks links(level);
  const Vector& at = links.Get(0).position;
  int bounces = 0;
  bool wasFalling = false, isBack = false;
  float lowest = 100, last = 0;
  for (int i = 0; i < 180; ++i) { // three seconds
    links.Update(1 / 60.0f, nullptr, 0.5f, log);
    const bool falls = links.Get(0).speed[1] < 0;
    bounces += wasFalling && !falls;
    wasFalling = falls;
    lowest = std::min(lowest, at[1]);
    CHECK(at[2] == 0);
    if (i == 59)
      CHECK(std::fabs(at[0] - 8) < 1);
    isBack |= at[0] < last;
    last = at[0];
  }
  CHECK(bounces >= 2 && lowest >= 0.9f && isBack);
}

// Events targeting Vexx: Turn off/on collision, kSpeed (channel 48), and kMoveX..kMoveZ (channels 54..56).
static void TestVexxEvents() {
  Scene scene({},
              {LinkOf(Cause("Embarked by"),
                      {Event("Turn off collision", {Value("es", 2)}),
                       Event("Turn on collision", {Value("es", 2), Value("ed", 0.25)}),
                       Event("ChCh", {Value("es", 2), Value("tach", 47), Value("v", 0)}),
                       Event("ChCh", {Value("es", 2), Value("tach", 53), Value("v", 12), Value("ed", 0.25)}),
                       Event("ChCh", {Value("es", 2), Value("tach", 54), Value("v", 7), Value("ed", 0.25)}),
                       Event("ChCh", {Value("es", 2), Value("tach", 55), Value("v", -4), Value("ed", 0.25)})})});
  scene.vexx.velocity = {3, 4, 0};
  scene.Step(true, 1, 0.1f);
  CHECK(!scene.log.orders.empty());
  if (!scene.log.orders.empty()) {
    const auto& first = scene.log.orders.back();
    CHECK(first.passes);
    CHECK(first.speed[0] && first.speed[1] && first.speed[2] && Near(*first.speed[0], 0) && Near(*first.speed[1], 0) && Near(*first.speed[2], 0));
  }
  scene.Step(true, 3, 0.1f);
  const auto& last = scene.log.orders.back();
  CHECK(!last.passes);
  CHECK(last.position && Near((*last.position)[0], 12) && Near((*last.position)[1], 7) && Near((*last.position)[2], -4));
}

// "Turn" looks up the direction once, when it begins: Vexx, who runs past the point meanwhile, must not turn around to it.
static void TestTurnPastPoint() {
  Scene scene({}, {LinkOf(Cause("Embarked by"), {Event("Turn", {Value("m", 5), Value("x", -1), Value("f", 1), Value("t", 0.4)})})});
  scene.Step(true, 1, 0.1f);
  scene.vexx.middle[0] = scene.vexx.place[0][3] = -3;
  scene.Step(true, 5, 0.1f);
  std::optional<float> last;
  for (const auto& order : scene.log.orders)
    last = order.degrees ? order.degrees : last;
  CHECK(last && std::fabs(std::remainder(*last - 90, 360.0f)) < 1);
}

// While the player turns a sundial, the stick on a touchscreen has to stay. In a scene there is nothing to steer.
static void TestSteering() {
  const auto give = [](int target, int vexx) { return Event("Controller", {Value("targetid", 1), Value("tact", target), Value("pact", vexx)}); };
  constexpr std::uint32_t kA = 0x40, kB = 0x80; // the sundials name A by its number, 6
  for (const bool hasStick : {true, false}) {
    Scene scene({}, {LinkOf(Cause("Embarked by"), {give(1, 2), Event("CoCh", {Value("targetid", 1), Value("cha", hasStick ? 31 : 36), Value("a", 0.002), Value("tach", 28)})}),
                     LinkOf(Cause("CoBu", {Value("b", 6)}), {give(2, 1)})});
    CHECK(!scene.links->StickSteers());
    scene.Step(true, 2);
    CHECK(!scene.links->VexxListens() && scene.links->StickSteers() == hasStick);
    CHECK(scene.links->OthersFeel(kA) && !scene.links->OthersFeel(kB));
    scene.links->SetButtons({kA, 0, kA}); // the jump gives the controller back
    scene.Step(true);
    CHECK(scene.links->VexxListens() && !scene.links->StickSteers() && !scene.links->OthersFeel(kA));
  }
}

int main() {
  TestSteering();
  TestTurnPastPoint();
  TestBounces();
  TestStop();
  TestRopeBridge();
  TestSettings();
  TestSinking();
  TestRiders();
  TestTilter();
  TestSeesaw();
  TestBouncer();
  TestFalling();
  TestSwitchedByRiders();
  TestSettingsOfHarmAndBounce();
  TestSlide();
  TestVexxEvents();
  TestRods();
  TestSpin();
  TestHarm();
  TestHarmOfCreatures();
  TestHarmOfBalls();
  TestKindsOfHarm();
  TestShaking();
  TestLevelTime();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
