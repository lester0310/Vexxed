// Tests of the objects that measure where Vexx is, and of what follows them.
#include "game/camera_shots.hpp"
#include "game/sensors.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;
using Kind = SensorSettings::Kind;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.001f) { return std::fabs(a - b) < most; }
static bool Near(const Vector& a, const Vector& b, float most = 0.001f) { return Length(a - b) < most; }

static void TestNearness() {
  SensorSettings sensor{Kind::Near};
  const auto measure = [&](const Vector& vexx) { return MeasureNearness(sensor, {1, 0, 0}, 20, vexx); }; // a radius of 10
  CHECK(Near(measure({1, 0, 0}), 1) && Near(measure({6, 0, 0}), 0.5f) && measure({11, 0, 0}) == 0 && measure({50, 0, 0}) == 0);
  CHECK(Near(measure({1, 5, 0}), 0.5f));
  sensor.ignoresHeight = true;
  CHECK(Near(measure({6, 99, 0}), 0.5f));
  sensor.leastRadius = 4;
  CHECK(Near(measure({4, 0, 0}), 1) && Near(measure({8, 0, 0}), 0.5f));
  sensor.isInverted = true;
  CHECK(Near(measure({4, 0, 0}), 0) && Near(measure({50, 0, 0}), 1));
  sensor = {Kind::Near, 11}; // too much: as if there was none
  CHECK(Near(measure({6, 0, 0}), 0.5f));
  sensor.leastRadius = 10;
  CHECK(measure({11, 0, 0}) == 1 && measure({12, 0, 0}) == 0);
}

static void TestLine() {
  const Matrix place = PlaceObject({5, 0, 0}, {0, 90, 0}, {1, 1, 8}); // 8 long, along x
  const float side = place[0][2] > 0 ? 1.0f : -1.0f;
  CHECK(Near(MeasureAlong(place, {5, 0, 0}), 0) && Near(MeasureAlong(place, {5 + 2 * side, 7, 3}), 0.25f));
  CHECK(MeasureAlong(place, {5 - 9 * side, 0, 0}) == 0 && MeasureAlong(place, {5 + 9 * side, 0, 0}) == 1);
  CHECK(MeasureAlong(PlaceObject({}, {}, {1, 1, 0}), {1, 1, 1}) == 0);
}

static LevelPath::Point At(float x, float y, float duration) {
  LevelPath::Point point;
  point.position = {x, y, 0};
  point.duration = duration;
  point.tension = 1;
  return point;
}

static void TestLengthOne() {
  const LevelPath path = LevelPath("a", 1, LevelPath::Type::Once, true, false, {At(0, 0, 7), At(30, 0, 1), At(30, 10, 50)}).WithLengthOne();
  CHECK(Near(path.Length(), 1) && Near(path.ArriveTime(1), 0.75f));
  CHECK(Near(path.Position(0.375f), {15, 0, 0}) && Near(path.Position(0.75f), {30, 0, 0}) && Near(path.Position(5), {30, 10, 0}));
  CHECK(Near(LevelPath("b", 1, LevelPath::Type::Once, true, false, {At(3, 0, 5)}).WithLengthOne().Position(0.5f), {3, 0, 0}));
}

// The objects have the numbers 1, 2, ... Vexx is number 1.
struct Film : LevelLinks::Output {
  LinkedLevel level;
  std::unique_ptr<LevelLinks> links;
  std::unique_ptr<CameraShots> shots;
  std::optional<CameraShots::Shot> shot;
  LevelLinks::Visitor vexx;

  Film() {
    level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>();
    Add();
    vexx.object = 1;
  }
  LinkedLevel::Object& Add(Parts own = {}, const std::string& code = "") {
    LinkedLevel::Object& object = level.objects.emplace_back();
    auto type = std::make_shared<LinkedLevel::Type>();
    type->code = code;
    if (code.starts_with("Camera"))
      type->camera = Group("actor_variables", {Value("timetoreachmaxstrength", 0), Value("timetoturnoff", -1)});
    object.type = type;
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.links = ReadLinks(Group("actor", std::move(own)));
    return object;
  }
  LinkedLevel::Object& AddSensor(Kind kind, float size, Parts own) {
    LinkedLevel::Object& object = Add(std::move(own));
    object.sensor.kind = kind;
    object.scale = {size, size, size};
    object.place = PlaceObject({}, {}, object.scale);
    return object;
  }
  void Run(float seconds, const Vector& where) {
    if (!links) {
      links = std::make_unique<LevelLinks>(level);
      shots = std::make_unique<CameraShots>(level);
    }
    vexx.middle = where;
    for (int i = 0; i < std::lround(seconds * 60); ++i) {
      links->Update(1 / 60.0f, &vexx, 0.5f, *this);
      shot = shots->Update(1 / 60.0f, *links, {{0, 9, 9}, {0, 0, 0}}, {});
    }
  }
};

static TextPart To(const std::string& name, int id, Parts more = {}) {
  more.push_back(Value("targetid", id));
  return Event(name, std::move(more));
}

// As wraith hearts have it: their animation goes faster when he is near.
static void TestHeart() {
  Film film;
  film.AddSensor(Kind::Near, 20, {LinkOf(Cause("Setup"), {To("CoCh", 3, {Value("cha", 45), Value("a", 6), Value("tach", 16), Value("app", 1), Value("min", 0.8), Value("max", 5)})}),
                                  LinkOf(Cause("Name", {Words("name", "go")}), {To("Turn on", 2)}),
                                  LinkOf(Cause("Name", {Words("name", "stop")}), {To("Turn off", 2)})});
  film.Add();
  film.Run(0.1f, {5, 0, 0});
  CHECK(!film.links->Get(2).isOn && Near(film.links->Get(3).animationSpeed, 0.8f)); // it waits
  LinkTrigger name;
  name.kind = CauseKind::Name;
  name.name = "go";
  film.links->TellAll(name, film);
  film.Run(0.1f, {5, 0, 0});
  CHECK(film.links->Get(2).isOn && Near(film.links->Get(3).animationSpeed, 3));
  film.Run(0.1f, {0, 0, 0});
  CHECK(Near(film.links->Get(3).animationSpeed, 5));
  film.Run(0.1f, {40, 0, 0});
  CHECK(Near(film.links->Get(3).animationSpeed, 0.8f));
  film.Run(0.1f, {5, 0, 0});
  name.name = "stop";
  film.links->TellAll(name, film);
  film.Run(0.1f, {0, 0, 0});
  CHECK(Near(film.links->Get(3).animationSpeed, 3)); // it keeps its last number
}

static void TestSpeedEvent() {
  Film film;
  film.Add({LinkOf(Cause("Setup"), {Event("ChCh", {Value("tach", 16), Value("v", 6)}), Event("ChCh", {Value("tach", 16), Value("v", -2), Value("ed", 0.5)})})});
  film.Run(0.1f, {});
  CHECK(Near(film.links->Get(2).animationSpeed, 6));
  film.Run(1, {});
  CHECK(film.links->Get(2).animationSpeed == 0); // never backwards
}

// A region turns the line on, which turns on the camera, which goes along its path as Vexx goes along the line.
static void TestCameraPath() {
  Film film;
  film.level.paths.emplace_back("way", 7, LevelPath::Type::Once, true, false, std::vector{At(0, 5, 0), At(40, 5, 3)});
  film.AddSensor(Kind::Along, 10, {LinkOf(Cause("Turned <on><off>", {Value("on", 1)}), {To("Turn on", 3)}), LinkOf(Cause("Turned off"), {To("Turn off", 3)}),
                                   LinkOf(Cause("Name", {Words("name", "go")}), {To("Turn on", 2)}), LinkOf(Cause("Name", {Words("name", "stop")}), {To("Turn off", 2)})});
  LinkedLevel::Object& camera = film.Add({}, "CameraPath");
  camera.pathId = 7;
  camera.position = {99, 99, 99};
  film.Run(0.1f, {0, 0, 5});
  CHECK(!film.shot && !film.shots->IsActive());
  LinkTrigger name;
  name.kind = CauseKind::Name;
  name.name = "go";
  film.links->TellAll(name, film);
  film.Run(0.1f, {0, 0, 0});
  CHECK(film.links->Get(3).isOn && film.shots->IsActive() && film.shot && Near(film.shot->eye, {0, 5, 0}, 0.1f));
  film.Run(4, {3, 0, 5});
  CHECK(Near(film.links->Get(3).told, 0.5f) && film.shot && Near(film.shot->eye, {20, 5, 0}, 0.1f));
  film.Run(4, {3, 0, 50});
  CHECK(film.shot && Near(film.shot->eye, {40, 5, 0}, 0.1f));
  name.name = "stop";
  film.links->TellAll(name, film);
  film.Run(0.1f, {0, 0, 5});
  CHECK(!film.links->Get(3).isOn && film.links->Get(3).told == 1 && !film.shot);
}

static void TestCameraPathSettings() {
  Film film;
  LinkedLevel::Object& still = film.Add({LinkOf(Cause("Setup"), {Event("Turn on")})}, "CameraPath"); // without a path, it stays where it is
  still.position = {1, 2, 3};
  still.camera = Group("actor_variables", {Value("preventusercameracontrol", 0)});
  film.Add({LinkOf(Cause("Setup"), {Event("Turn on")})}, "CameraPath").camera = Group("actor_variables", {Value("behavior", 1)}); // not supported
  film.Run(0.1f, {});
  CHECK(film.shot && Near(film.shot->eye, {1, 2, 3}) && !film.shots->IsActive()); // the player can still turn it
}

int main() {
  TestNearness();
  TestLine();
  TestLengthOne();
  TestHeart();
  TestSpeedEvent();
  TestCameraPath();
  TestCameraPathSettings();
  std::printf(failures == 0 ? "All tests passed.\n" : "%d checks failed.\n", failures);
  return failures != 0;
}
