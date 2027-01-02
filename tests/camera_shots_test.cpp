// Tests of the camera of scenes, and of the controller that they take away from the player.
#include "game/camera_shots.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(const Vector& a, const Vector& b, float most = 0.01f) { return Length(a - b) < most; }

struct Film : LevelLinks::Output {
  LinkedLevel level;
  std::unique_ptr<LevelLinks> links;
  std::unique_ptr<CameraShots> shots;
  std::optional<CameraShots::Shot> shot;
  CameraShots::Shot usual{{0, 0, 0}, {0, 0, 4}};
  Vector followed{0, 0, 4};
  const SolidWorld* world = nullptr;
  bool stands = false, hasFocus = true;
  LevelLinks::Visitor vexx;

  void Direct(std::size_t, const LinkEvent& event) override {
    if (event.kind == EventKind::Camera)
      shots->Handle(event);
  }
  Film() { level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>(); }
  LinkedLevel::Object& Add(Parts own = {}) {
    LinkedLevel::Object& object = level.objects.emplace_back();
    object.type = std::make_shared<LinkedLevel::Type>();
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.links = ReadLinks(Group("actor", std::move(own)));
    return object;
  }
  void AddAttractor(const Vector& position, Parts settings) {
    auto type = std::make_shared<LinkedLevel::Type>();
    type->camera = Group("actor_variables", {Value("timetoreachmaxstrength", 0), Value("timetoturnoff", -1)});
    LinkedLevel::Object& object = Add();
    object.type = type;
    object.position = position;
    object.place[0][3] = position[0];
    object.place[1][3] = position[1];
    object.place[2][3] = position[2];
    object.camera = Group("actor_variables", std::move(settings));
  }
  void Run(float seconds) {
    if (!links) {
      links = std::make_unique<LevelLinks>(level);
      shots = std::make_unique<CameraShots>(level);
    }
    for (int i = 0; i < std::lround(seconds * 60); ++i) {
      links->Update(1 / 60.0f, &vexx, 0.5f, *this);
      shot = shots->Update(1 / 60.0f, *links, usual, {followed, world, stands, hasFocus});
    }
  }
};

static TextPart To(const std::string& name, int id, float delay, Parts more = {}) {
  more.push_back(Value("targetid", id));
  more.push_back(Value("ed", delay));
  return Event(name, std::move(more));
}

static void TestCuts() {
  Film film;
  film.vexx.object = 1;
  film.Add(); // Vexx
  film.AddAttractor({10, 0, 0}, {Value("cinematicpriority", 1)});
  film.AddAttractor({10, 0, 5}, {Value("cinematicpriority", 1), Value("affectstarget", 1)});
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 1), To("Turn on", 3, 1), To("Turn off", 2, 2), To("Turn off", 3, 2),
                                    To("Camera", 1, 1, {Value("do", 0x90), Value("tfv", 40), Value("fvct", 0), Value("rdt", 90), Value("rdr", 1)}),
                                    To("Camera", 1, 2, {Value("do", 0x110), Value("tfv", -1), Value("fvct", 0)})})});
  film.Run(0.5f);
  CHECK(!film.shot && !film.shots->IsActive());
  film.Run(0.6f);
  CHECK(film.shot && film.shots->IsActive());
  if (!film.shot)
    return;
  CHECK(Near(film.shot->eye, {10, 0, 0}) && Near(film.shot->lookAt, {10, 0, 5}));
  CHECK(std::fabs(film.shot->fieldOfView - 30.53f) < 0.1f); // 40 from left to right
  const Matrix view = film.shot->View();
  CHECK(Near(Transform(view, {10, 0, 5}), {0, 0, -5}));
  CHECK(Near(Transform(view, {10, 1, 5}), {1, 0, -5})); // it leans: what is above comes to the right
  film.Run(1);
  CHECK(!film.shot && !film.shots->IsActive()); // back at once
}

// As over the maze in pyramid_below: the usual camera stands and follows nobody, so the points have the camera alone.
static void TestUsualStands() {
  for (const bool stands : {false, true}) {
    Film film;
    film.vexx.object = 1;
    film.Add();
    film.followed = {-150, 0, 0};
    film.stands = stands;
    film.hasFocus = !stands;
    film.AddAttractor({0, 10, 0}, {Value("timetoreachmaxstrength", 10), Value("cinematicpriority", 1)});
    film.AddAttractor({0, -5, 0}, {Value("affectstarget", 1), Value("playercamerahorzoffset", 5), Value("playercameravertoffset", 5)});
    film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0), To("Turn on", 3, 0)})});
    film.Run(2);
    CHECK(film.shot && Near(film.shot->eye, {0, 10, 0}, 0.1f) == stands);
  }
}

// Two cameras at once: each takes from the usual camera, and the smallest rest counts (CBlendedCamera), not that of the last one.
// So one that just fades in, after one that is fully there, does not give the usual camera its weight back.
static void TestTwoAtOnce() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.usual.eye = {3, 40, 3};
  film.AddAttractor({10, 0, 0}, {});
  film.AddAttractor({0, 0, 10}, {Value("timetoreachmaxstrength", 20)});
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0), To("Turn on", 3, 0)})});
  film.Run(2);
  CHECK(film.shot && film.shot->eye[2] > 0.001f && film.shot->eye[2] < 5);
  CHECK(film.shot && std::fabs(film.shot->eye[1]) < 0.01f && std::fabs(film.shot->eye[0] + film.shot->eye[2] - 10) < 0.01f);
}

static void TestSlowly() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.AddAttractor({10, 0, 0}, {Value("timetoreachmaxstrength", 2), Value("timetoturnoff", 1)});
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0), To("Turn off", 2, 8)})});
  film.Run(1);
  CHECK(film.shot && film.shot->eye[0] > 0.2f && film.shot->eye[0] < 5);
  CHECK(film.shot && Near(film.shot->lookAt, {0, 0, 4}));
  film.Run(6);
  CHECK(film.shot && Near(film.shot->eye, {10, 0, 0}, 0.1f));
  film.Run(1.5f);
  CHECK(film.shot && film.shot->eye[0] > 0.5f && film.shot->eye[0] < 9.9f);
  film.Run(6);
  CHECK(!film.shot);
}

static void TestController() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  constexpr double kStart = 0x800000;
  film.Add({LinkOf(Cause("Setup"), {Event("Controller", {Value("es", 2), Value("tact", 2)}), Event("Controller", {Value("tact", 1)}),
                                    Event("Set", {Value("es", 2), Value("off", 64)})}),
            LinkOf(Cause("CoBu", {Value("any", kStart)}), {Event("Controller", {Value("pact", 1)}), Event("Set", {Value("es", 2), Value("on", 64)})})});
  film.Run(0.1f);
  CHECK(!film.links->VexxListens() && !film.links->Get(1).isRendered);
  film.links->SetButtons({static_cast<std::uint32_t>(kStart), 0, static_cast<std::uint32_t>(kStart)});
  film.Run(0.1f);
  CHECK(film.links->VexxListens() && film.links->Get(1).isRendered);
}

// The last scene of the first level only hides him. He must not move unseen meanwhile.
static void TestHiddenBySet() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.Add({LinkOf(Cause("Setup"), {Event("Set", {Value("es", 2), Value("off", 64)}), Event("Set", {Value("es", 2), Value("on", 64), Value("ed", 1)})})});
  film.Run(0.5f);
  CHECK(!film.links->VexxListens());
  film.Run(1);
  CHECK(film.links->VexxListens());
}

// The first level skips its scene in this way: the object removes itself just before, in the list, it starts the lesson.
static void TestLastWords() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.Add({LinkOf(Cause("Setup"), {To("Remove", 2, 0.002f), To("Name.", 3, 0.001f, {Words("name", "lesson")}), To("Name.", 3, 1, {Words("name", "late")})})});
  film.Add({LinkOf(Cause("Name", {Words("name", "lesson")}), {To("Turn invisible", 3, 0)}),
            LinkOf(Cause("Name", {Words("name", "late")}), {To("Turn invisible", 4, 0)})});
  film.Add();
  film.Run(2);
  CHECK(film.links->Get(2).isRemoved);
  CHECK(!film.links->Get(3).isRendered); // in the same frame
  CHECK(film.links->Get(4).isRendered);  // a second later it is gone
}

// The first level waits in this way for a high jump.
static void TestVexxMoves() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.Add({LinkOf(Cause("Setup"), {Event("MachConn", {Value("es", 2), Value("a", 4)})}),
            LinkOf(Cause("ParentModeChange", {Words("new", "pulse_jump")}), {To("Turn invisible", 3, 0)})});
  film.Add();
  film.Run(0.1f);
  film.vexx.place[0][3] = film.vexx.middle[0] = 5;
  film.Run(0.1f);
  CHECK(Near(film.links->Get(2).position, {5, 0, 0})); // it goes with him
  film.links->ChangeVexxMode("run", "jump", film);
  film.Run(0.1f);
  CHECK(film.links->Get(3).isRendered);
  film.links->ChangeVexxMode("crouch", "pulse_jump", film);
  film.Run(0.1f);
  CHECK(!film.links->Get(3).isRendered);
}

// A camera that stays beside Vexx, five units away from him.
static void AddVector(Film& film, Parts settings) {
  film.AddAttractor({50, 50, 50}, std::move(settings));
  LinkedLevel::Object& object = film.level.objects.back();
  auto type = std::make_shared<LinkedLevel::Type>(*object.type);
  type->code = "CameraVector";
  object.type = type;
  object.place = {{{0, 0, -5, 50}, {0, 1, 0, 50}, {1, 0, 0, 50}}};
}

static void TestVector() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  AddVector(film, {Value("timetoturnoff", 1)});
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0), To("Turn off", 2, 8)})});
  film.Run(1);
  CHECK(film.shot && film.shots->IsActive() && Near(film.shot->eye, {5, 0, 4}, 0.1f));
  film.followed = {20, 3, 4}; // it goes with him
  film.Run(5);
  CHECK(film.shot && Near(film.shot->eye, {25, 3, 4}, 0.1f));
  CHECK(film.shot && Near(film.shot->lookAt, film.usual.lookAt));
  CHECK(!film.shots->TakeEnd());
  film.Run(2.1f);
  const auto end = film.shots->TakeEnd(); // the usual camera goes on from here
  CHECK(end && Near(*end, {25, 3, 4}, 0.1f));
  CHECK(!film.shots->TakeEnd());
}

// A camera on a circle around the object 2, whom Vexx fights: always behind Vexx
static void AddCircle(Film& film, Parts settings) {
  film.vexx.object = 1;
  film.Add();
  film.AddAttractor({0, 0, 0}, std::move(settings));
  LinkedLevel::Object& object = film.level.objects.back();
  auto type = std::make_shared<LinkedLevel::Type>(*object.type);
  type->code = "CameraCircle";
  object.type = type;
  object.scale = {20, 20, 20};
  object.position = {0, 7, 0};
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0)})});
  film.usual = {{0, 1, 12}, {0, 1, 8}};
  film.followed = {0, 1, 8};
}

static void TestCircle() {
  Film ring; // as wide as the object
  AddCircle(ring, {Value("playerverticaldifference", 3)});
  ring.Run(2);
  CHECK(ring.shot && Near(ring.shot->eye, {0, 4, 10}));
  ring.followed = ring.usual.lookAt = {8, 1, 0};
  ring.Run(4);
  CHECK(ring.shot && Near(ring.shot->eye, {10, 4, 0}, 0.1f));

  Film scene; // a circle of a scene is where it belongs at once, without the spring (CCameraCircleBehavior sets the flag 8)
  AddCircle(scene, {Value("playerverticaldifference", 3), Value("cinematicpriority", 1)});
  scene.Run(2);
  scene.followed = scene.usual.lookAt = {8, 1, 0};
  scene.Run(2.0f / 60);
  CHECK(scene.shot && Near(scene.shot->eye, {10, 4, 0}, 0.1f));

  Film level; // it stays as high as the object, and may be 90 degrees beside him
  AddCircle(level, {Value("playerverticaldifference", 3), Value("cameraylocked", 1), Value("maxyawdifference", 90)});
  level.Run(2);
  level.followed = level.usual.lookAt = {8, 1, 0};
  level.Run(4);
  CHECK(level.shot && Near(level.shot->eye, {0, 7, 10}, 0.1f));

  Film behind; // it goes back with him
  AddCircle(behind, {Value("playerverticaldifference", 2), Value("additionalradius", 6), Value("minimumradius", 12)});
  behind.usual.lookAt = behind.followed = {0, 7, 20};
  behind.Run(3);
  CHECK(behind.shot && Near(behind.shot->eye, {0, 9, 26}, 0.1f));
  behind.usual.lookAt = behind.followed = {0, 7, 1};
  behind.Run(5);
  CHECK(behind.shot && Near(behind.shot->eye, {0, 9, 12}, 0.1f)); // not nearer
}

// It looks at the object, and stands behind Vexx on the same line
static void TestBehindVexx() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.AddAttractor({0, 0, 0}, {Value("affectstarget", 1), Value("playercamerahorzoffset", 8), Value("playercameravertoffset", 4.5), Value("timetoturnoff", 0)});
  film.AddAttractor({0, 0, 0}, {Value("affectstarget", 1), Value("playercamerahorzoffset", 8)}); // one alone does nothing
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0), To("Turn off", 2, 8), To("Turn on", 3, 20)})});
  film.followed = {10, 0, 0};
  film.Run(4);
  CHECK(film.shot && Near(film.shot->eye, {18, 4.5f, 0}, 0.1f) && Near(film.shot->lookAt, {0, 0, 0}, 0.1f));
  film.followed = {0, 0, -5};
  film.Run(3);
  CHECK(film.shot && Near(film.shot->eye, {0, 4.5f, -13}, 0.1f));
  film.Run(3);
  CHECK(film.shots->TakeEnd()); // the usual camera goes on from there
  film.Run(14);
  CHECK(film.shot && Near(film.shot->eye, film.usual.eye, 0.1f) && Near(film.shot->lookAt, {0, 0, 0}, 0.1f));
}

static void TestPlayerTurns() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  AddVector(film, {Value("preventusercameracontrol", 0), Value("turnbackoncountdown", 2), Value("timetoturnoff", 0)});
  AddVector(film, {Value("preventusercameracontrol", 0), Value("timetoturnoff", 0)}); // does not come back
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0), To("Turn off", 2, 20)}), LinkOf(Cause("Setup"), {To("Turn on", 3, 30)})});
  const auto turn = [&](float seconds, bool turns) {
    for (int i = 0; i < std::lround(seconds * 60); ++i) {
      film.shots->SetPlayerTurns(turns);
      film.Run(1 / 60.0f);
    }
  };
  film.Run(1);
  CHECK(film.shot && !film.shots->IsActive()); // he may turn it
  turn(6, true);
  CHECK(!film.shot);
  turn(1.8f, false);
  CHECK(!film.shot);
  turn(1, false);
  CHECK(film.shot);
  turn(4, true);
  turn(0.5f, false); // now it waits
  turn(12, false);   // and the links have turned it off meanwhile
  CHECK(!film.shot);
  turn(6, false);
  CHECK(film.shot);
  turn(4, true);
  turn(5, false);
  CHECK(!film.shot);
}

static void TestWalls() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  AddVector(film, {Value("camcollisionwhileactive", 1)});
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0)})});
  SolidWorld world;
  CollisionMesh wall;
  wall.corners = {{3, -9, -9}, {3, -9, 19}, {3, 19, 4}};
  wall.faces.push_back({{0, 1, 2}, {-1, 0, 0}, 0});
  wall.faceLists = {0};
  wall.nodes = {{{3, -9, -9}, {3, 19, 19}, {}, 0, 1}};
  world.Place(world.AddMesh(std::move(wall)), kNoChange);
  film.world = &world;
  film.Run(2);
  CHECK(film.shot && film.shot->eye[0] > 2.5f && film.shot->eye[0] < 2.95f);
}

// A scene listens where it looks, and then where Vexx is again.
static void TestHearing() {
  Film film;
  film.Add({LinkOf(Cause("Setup"), {To("Camera", 2, 0, {Value("do", 0x1000)}), To("Camera", 2, 1, {Value("do", 0x2000)})})});
  film.Add();
  film.Run(0.5f);
  CHECK(film.links->HearsFrom() == 2);
  film.Run(1);
  CHECK(film.links->HearsFrom() == LevelLinks::kNone);
}

// The camera slides around a ring until it is 4 metres from what it looks at.
static void TestSlides() {
  using namespace vector_math;
  Film film;
  film.usual = {{0, 2, -20}, {3, 0, 0}};
  film.AddAttractor({0, 0, 6}, {Value("behavior", 2)});
  LinkedLevel::Object& object = film.level.objects.back();
  auto type = std::make_shared<LinkedLevel::Type>(*object.type);
  type->code = "CameraPath";
  object.type = type;
  object.slide.pathId = 9;
  std::vector<LevelPath::Point> points(4);
  const Vector places[] = {{-6, 0, 0}, {0, 0, 6}, {6, 0, 0}, {0, 0, -6}};
  for (std::size_t i = 0; i < 4; ++i) {
    points[i].position = places[i];
    points[i].duration = 1;
  }
  film.level.paths.push_back(LevelPath("", 9, LevelPath::Type::Loop, true, false, points));
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 1, 0)})});
  film.Run(0.1f);
  CHECK(film.shot && film.shot->eye[2] > 5);
  film.Run(4);
  CHECK(film.shot && std::fabs(Length(film.shot->eye - Vector{3, 0, 0}) - 4) < 0.3f);
}

// A CameraVector hitting a wall at an angle slides along the wall plane rather than stopping at first contact,
// and SoftLookAt slows look-at changes briefly.
static void TestWallSlideAndSoftLookAt() {
  Film film;
  film.vexx.object = 1;
  film.Add();
  film.AddAttractor({50, 50, 50}, {Value("camcollisionwhileactive", 1)});
  LinkedLevel::Object& object = film.level.objects.back();
  auto type = std::make_shared<LinkedLevel::Type>(*object.type);
  type->code = "CameraVector";
  object.type = type;
  // Offset = {5, 0, 5} (diagonal into wall at x = 3)
  object.place = {{{0, 0, -5, 50}, {0, 1, 0, 50}, {1, 0, -5, 50}}};
  film.Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0)})});
  SolidWorld world;
  CollisionMesh wall;
  wall.corners = {{3, -9, -9}, {3, -9, 25}, {3, 19, 25}, {3, 19, -9}};
  wall.faces.push_back({{0, 1, 2}, {-1, 0, 0}, 0});
  wall.faces.push_back({{0, 2, 3}, {-1, 0, 0}, 0});
  wall.faceLists = {0, 1};
  wall.nodes = {{{3, -9, -9}, {3, 19, 25}, {}, 0, 2}};
  world.Place(world.AddMesh(std::move(wall)), kNoChange);
  film.world = &world;
  film.followed = {0, 0, 4};
  film.Run(2);
  // Wall stops x near 2.85, while sliding carries z past first-contact (~6.85) toward 9.
  CHECK(film.shot && film.shot->eye[0] > 2.5f && film.shot->eye[0] < 2.95f && film.shot->eye[2] > 8.2f);

  // SoftLookAt slows look-at transitions.
  Film normal, soft;
  for (Film* f : {&normal, &soft}) {
    f->vexx.object = 1;
    f->Add();
    f->AddAttractor({20, 0, 4}, {Value("affectstarget", 1), Value("timetoreachmaxstrength", 0.5)});
    f->Add({LinkOf(Cause("Setup"), {To("Turn on", 2, 0)})});
    f->Run(1 / 60.0f);
  }
  soft.shots->SoftLookAt(0.2f);
  normal.Run(0.1f);
  soft.Run(0.1f);
  CHECK(normal.shot && soft.shot && soft.shot->lookAt[0] < normal.shot->lookAt[0] * 0.6f);
}

int main() {
  TestWallSlideAndSoftLookAt();
  TestCircle();
  TestVector();
  TestBehindVexx();
  TestPlayerTurns();
  TestWalls();
  TestVexxMoves();
  TestLastWords();
  TestCuts();
  TestSlowly();
  TestTwoAtOnce();
  TestUsualStands();
  TestController();
  TestHiddenBySet();
  TestSlides();
  TestHearing();
  std::printf(failures == 0 ? "All tests passed.\n" : "%d checks failed.\n", failures);
  return failures != 0;
}
