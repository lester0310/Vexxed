// Tests of the way from heart to heart: the hub, the choice of a heart, and the rifts, with levels made here.
#include "files/model_cut.hpp"
#include "game/heart_choice.hpp"
#include "game/hub.hpp"
#include "game/portals.hpp"
#include "link_builder.hpp"
#include "video/follow_camera.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static const char kGame[] = "data\\history\\game.hst";

static bool IsNear(const Vector& a, const Vector& b) {
  return std::fabs(a[0] - b[0]) < 0.001f && std::fabs(a[1] - b[1]) < 0.001f && std::fabs(a[2] - b[2]) < 0.001f;
}

struct Scene {
  LinkedLevel level;
  LevelLinks::Output output;
  std::unique_ptr<LevelLinks> links;

  Scene() { level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>(); } // the level itself is 0
  LinkedLevel::Object& Add(LinkedLevel::Type type, const std::string& name, Vector position, Vector degrees = {0, 0, 0}, Parts links = {}) {
    LinkedLevel::Object& object = level.objects.emplace_back();
    object.type = std::make_shared<LinkedLevel::Type>(std::move(type));
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.name = name;
    object.position = position;
    object.degrees = degrees;
    object.place = PlaceObject(position, degrees, {1, 1, 1});
    object.links = ReadLinks(Group("actor", std::move(links)));
    return object;
  }
  void AddRift(const std::string& name, Vector position, float degrees, int flags = 0) {
    LinkedLevel::Type type;
    type.portal = Group("actor_variables", {Words("po_l", "$/Data/Levels/There.atr"), Words("po_n", "other"), Value("po_t", 8), Value("po_f", flags)});
    type.size = {4, 6, 0};
    type.model = "door.mtf";
    Add(std::move(type), name, position, {0, degrees, 0});
  }
  void Start(LevelLinks::SavedValues saved = {}) { links = std::make_unique<LevelLinks>(level, 1, std::move(saved)); }
  void Step(int times = 1) {
    for (int i = 0; i < times; ++i)
      links->Update(1 / 60.0f, nullptr, 0.5f, output);
  }
  void Share(const LevelLinks::SavedValues& values) { links->ShareSaved(values, output); }
};

static void TestHearts() {
  CHECK(hearts::NumberOf(1, 1) == 1 && hearts::NumberOf(2, 1) == 11);
  CHECK(hearts::NumberOf(hearts::kWorlds, hearts::CountIn(hearts::kWorlds)) == 81); // all of them
  CHECK(hearts::CountIn(0) == 0 && hearts::CountIn(10) == 0);
  CHECK(hearts::GoAround(9, 0) == std::pair(0, 0) && hearts::GoAround(-1, 8) == std::pair(8, 0)); // the last world has 8
  CHECK(hearts::HintFor(4).isInAddendum && hearts::HintFor(4).number == 53);
  CHECK(hearts::HintFor(0).number == 0 && hearts::HintFor(82).number == 0);
}

static void TestSavedAtBeginning() {
  Scene scene;
  const auto count = [](int item) { return Event("Hist", {Words("hstf", kGame), Value("itm", item), Value("val", 1), Value("fnc", 1)}); };
  const auto cause = [](int first) {
    return Cause("History", {Words("hstf", kGame), Value("itm", 57), Value("comp", 0), Value("val", 2), Value("ios", first)});
  };
  scene.Add({}, "", {}, {}, {LinkOf(cause(0), {count(20)}), LinkOf(cause(1), {count(21)})});
  scene.Start({{{kGame, 57}, 2}});
  scene.Step(3);
  CHECK(scene.links->Saved(kGame, 20) == 1); // it hears what was saved before
  CHECK(scene.links->Saved(kGame, 21) == 0); // but not if it only wants to hear changes
  scene.Share({{{kGame, 57}, 1}});
  scene.Share({{{kGame, 57}, 2}});
  CHECK(scene.links->Saved(kGame, 20) == 2 && scene.links->Saved(kGame, 21) == 1);
}

static void TestHub() {
  const auto share = [](Scene& scene) { return [&scene](const LevelLinks::SavedValues& values) { scene.Share(values); }; };
  { // In a world: it is marked as seen, and a link can ask for the hub.
    Scene scene;
    Hub hub;
    LevelLinks::SavedValues saved{{{kGame, 52}, 3}};
    hub.Prepare("data\\levels\\there.atr", saved);
    scene.Start(saved);
    CHECK(!hub.Update(*scene.links, share(scene)));
    CHECK(scene.links->Saved(hearts::kWorldsSeenFile, 3) == 1);
    Hub::Ask(*scene.links, Hub::Warp::Alone);
    CHECK(hub.Update(*scene.links, share(scene)));
  }
  { // A heart and a power open the same menu for saving. Only a heart leads to the hub.
    Scene scene;
    scene.Start();
    CHECK(!Hub::AskWithHeart(*scene.links) && scene.links->Saved(kGame, 85) == 0);
    scene.links->SetSaved(kGame, 56, 1);
    CHECK(Hub::AskWithHeart(*scene.links) && scene.links->Saved(kGame, 85) == 1);
  }
  { // In the hub: its links hear how he came, but only when they are ready, and the rift that was open opens again.
    Scene scene;
    const auto hears = [](int item, int counter) {
      return LinkOf(Cause("History", {Words("hstf", kGame), Value("itm", item), Value("comp", 0), Value("val", 1)}),
                    {Event("Hist", {Words("hstf", kGame), Value("itm", counter), Value("val", 1), Value("fnc", 1)})});
    };
    scene.Add({}, "", {}, {}, {hears(85, 20), hears(103, 21)});
    Hub hub;
    LevelLinks::SavedValues saved{{{kGame, 85}, 1}, {{kGame, 76}, 4}, {{kGame, 106}, 1}};
    hub.Prepare(Hub::kLevel, saved);
    CHECK((saved[{kGame, 85}] == 0 && saved[{kGame, 76}] == 0 && saved[{kGame, 57}] == 4));
    scene.Start(saved);
    for (int i = 0; i < 10; ++i) {
      scene.Step();
      CHECK(!hub.Update(*scene.links, share(scene)));
    }
    CHECK(scene.links->Saved(kGame, 20) == 1 && scene.links->Saved(kGame, 21) == 1);
    CHECK(scene.links->Saved(kGame, 85) == 0); // so that he can come again
  }
}

static void TestWorldNumbers() {
  CHECK(Hub::WorldOf("data\\levels\\world1\\split\\ac3\\ac3.atr") == 3);
  CHECK(Hub::WorldOf("data\\levels\\world6\\final\\level3\\level3.atr") == 9 && Hub::WorldOf(Hub::kLevel) == 0);
  Hub hub;
  LevelLinks::SavedValues saved{{{kGame, 52}, 10}};
  hub.Prepare("data\\levels\\world1\\split\\ac3\\ac3.atr", saved);
  CHECK((saved[{kGame, 52}] == 3));
  hub.Prepare("data\\levels\\there.atr", saved); // inside a world, it stays
  CHECK((saved[{kGame, 52}] == 3));
}

static void TestRifts() {
  Scene here, there;
  here.AddRift("rift_1", {10, 3, 0}, 90); // its front looks to the greater x
  there.AddRift("other", {0, 3, 50}, 0);
  here.Start();
  here.Step();
  Portals portals(here.level);
  CHECK(!portals.FindOpening(*here.links, {19, 1, 0})); // too far
  const auto opening = portals.FindOpening(*here.links, {13, 1, 0});
  CHECK(opening && opening->way.level == "data\\levels\\there.atr" && opening->way.entrance == "other");

  CHECK(!portals.Update(*here.links, {10.5f, 1, 0}));
  if (opening) {
    CHECK(opening->corners.size() == 4 && IsNear(opening->front, {1, 0, 0}));
    Model door; // wide at the top, with a point in the middle, and one that is no corner
    door.vertices.emplace_back();
    door.low = {-3, -3, 0};
    door.high = {3, 4, 0};
    for (const Vector& corner : {Vector{0, 4, 0}, {-3, 3, 0}, {-2, -3, 0}, {0, -3, 0}, {3, 3, 0}, {2, -3, 0}})
      for (const float value : corner)
        for (int shift = 24; shift >= 0; shift -= 8)
          door.vertices[0].positions.push_back(static_cast<std::uint8_t>(std::bit_cast<std::uint32_t>(value) >> shift));
    portals.TakeShapes(here.level, [&](const std::string&) { return std::optional(door); });
    const auto shaped = portals.FindOpening(*here.links, {13, 1, 0});
    CHECK(shaped && shaped->corners.size() == 5);
  }
  const auto way = portals.Update(*here.links, {9.5f, 1, 0});
  CHECK(way && way->level == "data\\levels\\there.atr");
  CHECK(!portals.Update(*here.links, {10.5f, 1, 0})); // not from the back
  CHECK(!portals.Update(*here.links, {10.5f, 1, 3}));
  CHECK(!portals.Update(*here.links, {9.5f, 1, 3})); // beside it
  {
    Scene closed;
    closed.AddRift("rift_1", {10, 3, 0}, 90, 1); // only to look into it
    closed.Start();
    closed.Step();
    Portals none(closed.level);
    CHECK(none.FindOpening(*closed.links, {13, 1, 0}) && !none.Update(*closed.links, {10.5f, 1, 0}) && !none.Update(*closed.links, {9.5f, 1, 0}));
  }

  // What goes in at the front comes out at the front, and what is on his right stays there.
  if (opening) {
    const auto through = Portals::Through(*opening, there.level);
    CHECK(through && IsNear(Transform(*through, {10, 3, 0}), {0, 3, 50}) && IsNear(Transform(*through, {9, 4, 0}), {0, 4, 51}));
    CHECK(through && IsNear(Transform(*through, {10, 3, 1}), {1, 3, 50}));
    CHECK(!Portals::Through(*opening, here.level)); // nothing has this name there
  }
  const auto exit = Portals::FindExit(there.level, "other", SolidWorld());
  CHECK(exit && exit->position[2] > 51 && exit->position[1] < 3);
  CHECK(!Portals::FindExit(there.level, "nobody", SolidWorld()));
}

static void TestCameraInRift() {
  FollowCamera camera;
  camera.Start({0, 1, 0}, 0); // behind him is the greater z
  const Vector before = camera.eye;
  const Matrix through{{{1, 0, 0, 100}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
  camera.GoThrough(through, {100, 1, 0.5f}, {0, 0, -1});
  CHECK(IsNear(camera.eye, before + Vector{100, 0, 0}));
  // A wall right behind him, where the rift is, does not stop it before it is through.
  CollisionMesh mesh;
  mesh.corners = {{90, -5, 1}, {90, 20, 1}, {110, 20, 1}, {110, -5, 1}};
  mesh.faces = {{{0, 1, 2}, {0, 0, -1}, 0}, {{0, 2, 3}, {0, 0, -1}, 0}};
  mesh.faceLists = {0, 1};
  mesh.nodes = {{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  SolidWorld wall;
  wall.Place(wall.AddMesh(mesh), kNoChange);
  camera.Step(wall, {100, 1, 0}, {}, {});
  CHECK(camera.eye[2] > 3);
  for (int i = 1; i < 54; ++i)
    camera.Step(wall, {100, 1, -4}, {}, {});
  CHECK(std::fabs(std::fabs(camera.eye[0] - 100) - 0.7f) < 0.01f && std::fabs(camera.eye[2] + 0.3f) < 0.01f); // beside the rift
  FollowCamera other;
  other.Start({100, 1, 0}, 0);
  other.Step(wall, {100, 1, 0}, {}, {});
  CHECK(other.eye[2] < 1);
}

static void TestCut() {
  Model model;
  model.materials.resize(1);
  auto& vertices = model.vertices.emplace_back();
  const auto add = [&](float x, float z) {
    for (const float value : {x, 0.0f, z}) {
      const auto bits = std::bit_cast<std::uint32_t>(value);
      for (int shift = 24; shift >= 0; shift -= 8)
        vertices.positions.push_back(static_cast<std::uint8_t>(bits >> shift));
    }
  };
  for (const float z : {-2.0f, -1.0f, 1.0f, 2.0f}) { // a strip that goes through the plane at z = 0
    add(0, z);
    add(1, z);
  }
  Model::Strips strips;
  strips.commands = {0x98 | Model::kVertexFormat, 0, 8};
  for (std::uint8_t i = 0; i < 8; ++i)
    strips.commands.insert(strips.commands.end(), {0, i, 0, 0, 0, 0, 0, 0, 0, 0});
  model.strips.push_back(strips);
  model.MeasurePieces();
  const Matrix place{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
  ModelCut cut(model, place, {0, 0, 0}, {0, 0, 1});
  CHECK(!cut.IsEmpty());
  cut.Swap(model);
  CHECK(model.strips[0].commands.size() == 3 + 4 * 3 * 10); // of six triangles, two are completely behind it
  CHECK(model.strips[0].commands[0] == (0x90 | Model::kVertexFormat));
  cut.Swap(model);
  CHECK(model.strips[0].commands == strips.commands);
  CHECK(ModelCut(model, place, {0, 0, -9}, {0, 0, 1}).IsEmpty()); // all of it is in front
}

static void TestAfterDeath() {
  CHECK(Hub::LevelAfterDeath("data\\levels\\world5\\final\\level3\\escher_6\\escher_6.atr").ends_with("\\pyramid_below.atr"));
  CHECK(Hub::LevelAfterDeath("data\\levels\\world5\\final\\level3\\escher_7\\escher_7.atr").empty());
  CHECK(Hub::LevelAfterDeath(Hub::kLevel).empty());
  CHECK(Hub::IsCubeRoom("data/levels/world5/final/level3/escher_1/escher_1.atr") && !Hub::IsCubeRoom("data\\levels\\world5\\final\\level3\\pyramid_below\\pyramid_below.atr"));
}

static void TestPortalExtras() {
  // Same-level portal, height limits, x1.1 hysteresis, Opened/Closed events, monitored actors, and cross-portal checks.
  Scene level;
  auto makeLocalRift = [&](const char* name, const char* target, Vector pos, float yaw) {
    auto type = std::make_shared<LinkedLevel::Type>();
    type->code = "Portal";
    type->size = {4, 4, 0.2f};
    type->portal = TextPart{"actor_variables", "", {}, {{"po_n", target, {}, {}}, {"po_t", "", {6}, {}}, {"mirror", "", {1}, {}}, {"status", "", {1}, {}}, {"xresolution", "", {512}, {}}, {"yresolution", "", {256}, {}}}};
    LinkedLevel::Object obj;
    obj.name = name;
    obj.type = type;
    obj.position = pos;
    obj.degrees = {0, yaw, 0};
    obj.place = PlaceObject(pos, obj.degrees, obj.scale);
    level.level.objects.push_back(std::move(obj));
  };
  makeLocalRift("p_a", "p_b", {10, 3, 0}, 90);
  makeLocalRift("p_b", "p_a", {50, 3, 0}, 270);
  level.Start();
  level.Step();

  Portals portals(level.level);
  const auto settings = portals.SettingsOf(1);
  CHECK(settings && settings->mirror && settings->status && settings->xResolution == 512 && settings->yResolution == 256);

  // Height limit rejects position way above the portal even if horizontally within 6m
  CHECK(!portals.FindOpening(*level.links, {13, 20, 0}));
  // Opening inside range emits Opened
  const auto opened = portals.UpdateAutomatic(*level.links, {15, 3, 0});
  CHECK(opened.size() == 1 && opened[0].kind == Portals::Event::Kind::Opened && opened[0].portal == 1 && opened[0].target == 2);
  // x1.1 hysteresis: stays open at 6.3m (< 6.6m), closes at 7.0m
  CHECK(portals.UpdateAutomatic(*level.links, {16.3f, 3, 0}).empty());
  const auto closed = portals.UpdateAutomatic(*level.links, {17.0f, 3, 0});
  CHECK(closed.size() == 1 && closed[0].kind == Portals::Event::Kind::Closed && closed[0].portal == 1);
  // A dead player opens none, and one that is open closes (UpdateAutomaticPortal asks IsDead).
  CHECK(portals.UpdateAutomatic(*level.links, {15, 3, 0}, false).empty());
  CHECK(portals.UpdateAutomatic(*level.links, {15, 3, 0}).size() == 1);
  const auto died = portals.UpdateAutomatic(*level.links, {15, 3, 0}, false);
  CHECK(died.size() == 1 && died[0].kind == Portals::Event::Kind::Closed);
  CHECK(portals.UpdateAutomatic(*level.links, {17.0f, 3, 0}).empty());

  // Same-level Opening & Through transform
  const auto opening = portals.FindOpening(*level.links, {13, 3, 0});
  CHECK(opening && opening->way.isSameLevel && opening->way.targetObject == 2);
  const auto through = opening ? Portals::Through(*opening, level.level) : std::nullopt;
  CHECK(through && IsNear(Transform(*through, {10, 3, 0}), {50, 3, 0}));

  // IsCloseToCrossing & CrossPortalActors
  CHECK(portals.IsCloseToCrossing(1, {10.2f, 3, 0}, Vector{11, 3, 0}));
  CHECK(!portals.IsCloseToCrossing(1, {10.2f, 3, 0}, Vector{9, 3, 0})); // camera behind
  portals.AddCrossPortalActor(42);
  CHECK(portals.CrossPortalActors().size() == 1);
  portals.RemoveCrossPortalActor(42);
  CHECK(portals.CrossPortalActors().empty());

  // Monitored arbitrary actor crossing
  Vector actorPos{11, 3, 0};
  portals.AddActorToMonitor(1, 7, 0, actorPos);
  CHECK(portals.UpdateNearbyActors(*level.links, [&](std::size_t) { return actorPos; }).empty());
  actorPos = {9, 3, 0}; // crossed to back side
  const auto crossed = portals.UpdateNearbyActors(*level.links, [&](std::size_t) { return actorPos; });
  CHECK(crossed.size() == 1 && crossed[0].actor == 7 && crossed[0].portal == 1);
}

int main() {
  TestPortalExtras();
  TestAfterDeath();
  TestHearts();
  TestSavedAtBeginning();
  TestHub();
  TestWorldNumbers();
  TestRifts();
  TestCameraInRift();
  TestCut();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
