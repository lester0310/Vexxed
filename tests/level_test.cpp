// Tests of the compiled text reader and of the level reader, with files made here.
#include "files/compiled_text.hpp"
#include "files/level.hpp"
#include "part_builder.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <tuple>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes out;
  for (const Bytes& part : parts)
    out.insert(out.end(), part.begin(), part.end());
  return out;
}
static Bytes Name(const std::string& text) {
  return Join({{static_cast<std::uint8_t>(text.size())}, Text(text), {0}});
}
// A part whose size is stored in 2 bytes
static Bytes Part2(int type, const std::string& name, const Bytes& contents) {
  const auto size = contents.size();
  return Join({{static_cast<std::uint8_t>(0x80 | type), 0, static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)},
               Name(name), contents});
}
static Bytes TextOf(const std::string& name, const std::string& text) { return Part2(11, name, Join({Text(text), {0}})); }
static Bytes File(std::initializer_list<Bytes> parts) { return Join({{1}, Text("ati"), Join(parts)}); }
static Bytes Object(const std::string& type, float x, float yaw, float scale, const Bytes& settings = {}) {
  return Part2(2, "ACTOR", Join({Name(type), Part2(10, "POS", Data(x, 0.0f, 0.0f)), Part2(10, "ROT", Data(0.0f, yaw, 0.0f)),
                                 Part2(10, "SCALE", Data(scale, scale, scale)), Part2(1, "ACTOR_VARIABLES", settings)}));
}
static Bytes Entrance(const std::string& name, float x) {
  return Part2(2, "ACTOR", Join({Name("Y:\\Data\\jinxstartpoint.atr"), TextOf("NAME", name), Part2(10, "POS", Data(x, 0.0f, 0.0f))}));
}
static Bytes Type(const std::string& model, const std::string& list = "", const Bytes& settings = {}, const std::string& code = "Actor") {
  Bytes contents = Join({Name("Y:\\Data\\x.atr"), TextOf("ACTOR_CODE", code)});
  if (!model.empty())
    contents = Join({contents, TextOf("ACTOR_MESH", model)});
  if (!list.empty())
    contents = Join({contents, TextOf("ACTORINSTANCES", list)});
  return File({Part2(2, "ACTOR", Join({contents, Part2(1, "ACTOR_VARIABLES", settings)}))});
}

static void TestCompiledText() {
  std::string error;
  const Bytes good = File({Part2(1, "Group", Join({
      Part2(5, "a", {0xFF, 2}), Part2(6, "b", {0xFF, 0xFE}), Part2(7, "c", Data(0xFFFFFFFDu)), Part2(8, "d", {200}),
      Part2(9, "e", {1, 0}), Part2(10, "f", Data(1.5f)), TextOf("g", "Hello"),
      Join({{0x05, 0}, Name("none")}),                      // without a size
      Join({{0x45, 0, 1}, Name("small"), {7}}),             // a size of 1 byte
      Join({{0xE5, 0, 0, 0, 0, 1, 0, 9}, Name("big"), {8}}), // a size of 4 bytes, and a count
      Part2(12, "texts", Join({{0, 4}, Text("idle"), {0, 0, 6}, Text("active"), {0}}))
  }))});
  const auto parts = ParseCompiledText(good, error);
  CHECK(parts && parts->size() == 1 && (*parts)[0].name == "group" && (*parts)[0].parts.size() == 11);
  if (parts && parts->size() == 1) {
    const TextPart& group = (*parts)[0];
    const auto number = [&](const char* name) { return group.Find(name) ? group.Find(name)->Number(99) : 98; };
    CHECK(number("a") == -1 && group.Find("a")->numbers.size() == 2 && number("b") == -2 && number("c") == -3);
    CHECK(number("d") == 200 && number("e") == 256 && number("f") == 1.5 && group.Find("g")->text == "Hello");
    CHECK(group.Find("texts") && group.Find("texts")->texts == std::vector<std::string>({"idle", "active"}));
    CHECK(number("none") == 99 && number("small") == 7 && number("big") == 8 && !group.Find("other"));
  }
  CHECK(!ParseCompiledText({}, error) && !ParseCompiledText(Text("Actor = \"plain text\""), error));
  for (std::size_t size = 5; size < good.size(); ++size)
    CHECK(!ParseCompiledText(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
  Bytes deep;
  for (int i = 0; i < 100; ++i)
    deep = Part2(1, "g", deep);
  CHECK(!ParseCompiledText(File({deep}), error));
}

static void TestLevel() {
  std::map<std::string, Bytes> disc;
  const auto read = [&](const std::string& name, std::string& error) -> std::optional<Bytes> {
    const auto found = disc.find(name);
    if (found == disc.end()) {
      error = "missing: " + name;
      return std::nullopt;
    }
    return found->second;
  };
  const Bytes off = Part2(8, "A_SOFF", {192}), on = Part2(8, "A_SON", {64});
  disc["data\\level.atr"] = Type("$\\Data\\ground.mtf", "$\\Data\\level.ati");
  disc["data\\tree.atr"] = Type("$/\\DATA\\tree.mtf");
  disc["data\\ghost.atr"] = Type("$\\Data\\ghost.mtf", "", off);
  disc["data\\region.atr"] = Type("");
  disc["data\\jinxstartpoint.atr"] = Type("");
  disc["data\\sky.atr"] = Type("$\\Data\\sky.mtf", "", {}, "SkyColorSphere");
  disc["data\\clouds.atr"] = Type("$\\Data\\clouds.mtf", "", {}, "Clouds");
  disc["data\\sun.atr"] = Type("$\\Data\\sun.mtf", "", Join({Part2(10, "SunX", Data(10.0f)), Part2(10, "SuPi", Data(30.0f))}), "Sun");
  disc["data\\helper.atr"] = Type("$\\Data\\box.mtf", "", {}, "CameraVector");
  disc["data\\rift.atr"] = Type("$\\Data\\surface.mtf", "", {}, "Portal"); // the game never draws its surface
  disc["data\\tapestry.atr"] = Type("$\\Data\\cloth.mtf", "", Part2(8, "SNAPSHOT", {1}), "Portal");
  disc["data\\house.atr"] = Type("$\\Data\\house.mtf", "$\\Data\\house.ati");
  disc["data\\house.ati"] = File({Object("Y:\\Data\\tree.atr", 1, 0, 1)});
  disc["data\\level.ati"] = File({
      Object("Y:\\Data\\tree.atr", 5, 90, 2), Object("Y:\\Data\\ghost.atr", 0, 0, 1), Object("Y:\\Data\\ghost.atr", 7, 0, 1, on),
      Object("Y:\\Data\\region.atr", 0, 0, 1), Object("Y:\\Data\\jinxstartpoint.atr", 3, 45, 1),
      Object("Y:\\Data\\clouds.atr", 6, 0, 1, Part2(10, "SpinY", Data(-120.0f))), Object("Y:\\Data\\sun.atr", 0, 0, 1),
      Object("Y:\\Data\\sky.atr", 0, 0, 1), Object("Y:\\Data\\helper.atr", 0, 0, 1), Object("Y:\\Data\\gone.atr", 0, 0, 1),
      Object("Y:\\Data\\tree.atr", 0, 0, 1, Part2(10, "HIDE", Data(-1.0f))),
      Object("Y:\\Data\\tree.atr", 0, 0, 1, Part2(10, "A_ALP", Data(0.0f))),
      Object("Y:\\Data\\tree.atr", 0, 0, 1, Part2(4, "INVISIBLE", {1})),
      Object("Y:\\Data\\house.atr", 10, 90, 2), Object("Y:\\Data\\rift.atr", 0, 0, 1), Object("Y:\\Data\\tapestry.atr", 0, 0, 1), Part2(1, "NAVDATA", {})});
  std::string error;
  const auto level = Level::Load("Data/level.atr", read, error);
  CHECK(level.has_value());
  if (level) {
    CHECK(level->objects.size() == 6 && level->hidden == 6 && level->objects.back().model == "data\\cloth.mtf" && level->unknown == 1);
    using Kind = Level::Backdrop::Kind;
    CHECK(level->backdrops.size() == 3);
    if (level->backdrops.size() == 3) { // in the order in which they are drawn
      const auto& [colors, sun, clouds] = std::tie(level->backdrops[0], level->backdrops[1], level->backdrops[2]);
      CHECK(colors.kind == Kind::ColorSphere && colors.model == "data\\sky.mtf" && Near(colors.place[0][0], 195));
      CHECK(sun.number != 0 && sun.number != clouds.number);
      CHECK(sun.kind == Kind::Sun && sun.orbit.radiusX == 10 && sun.orbit.tilt[0] == 30);
      CHECK(clouds.kind == Kind::WithOffset && clouds.place[0][3] == 6 && clouds.turnSeconds[1] == -120);
    }
    CHECK(level->start && level->start->position[0] == 3 && level->start->degrees == 45);
  }
  if (level && level->objects.size() == 5) {
    const auto& o = level->objects;
    CHECK(o[0].model == "data\\ground.mtf" && o[0].place == kNoChange && o[1].model == "data\\tree.mtf");
    // Twice as large, a quarter around the vertical axis (z becomes x), then moved
    const auto point = Transform(o[1].place, {0, 1, 1});
    CHECK(Near(point[0], 7) && Near(point[1], 2) && Near(point[2], 0));
    CHECK(o[2].model == "data\\ghost.mtf" && o[2].place[0][3] == 7);
    CHECK(o[3].model == "data\\house.mtf" && o[4].model == "data\\tree.mtf");
    // The tree of the house: 1 to its right, but the house is turned and twice as large
    const auto tree = Transform(o[4].place, {0, 0, 1});
    CHECK(Near(tree[0], 12) && Near(tree[2], -2));
  }
  disc["data\\house.ati"] = File({Object("Y:\\Data\\house.atr", 0, 0, 1)}); // contains itself
  CHECK(!Level::Load("data\\level.atr", read, error));
  disc["data\\level.ati"] = File({Object("Y:\\Data\\tree.atr", std::numeric_limits<float>::infinity(), 0, 1)});
  CHECK(!Level::Load("data\\level.atr", read, error));
  CHECK(!Level::Load("data\\other.atr", read, error));

  // Characters: their size, their first animation, and Vexx as the starting point
  const auto mode = [](const std::string& name, const std::string& file, const Bytes& more = {}) {
    return Part2(2, "MODE", Join({Name(name), Part2(1, "ANIM", Join({TextOf("ANIM_FILE", file), more}))}));
  };
  const auto character = [&](const std::string& code, const Bytes& modes) {
    return File({Part2(2, "ACTOR", Join({Name("x"), TextOf("ACTOR_CODE", code), TextOf("ACTOR_MESH", "$\\Data\\a.atf"),
                                         Part2(10, "SCALE", Data(0.5f)), Part2(10, "GRND_Y", Data(-3.0f)), Part2(1, "MODES", modes)}))});
  };
  disc["data\\bug.atr"] = character("Creature", Join({mode("die", "$/\\Data\\die.anm"), mode("Patrol", "$\\Data\\fly.anm"),
      mode("Idle", "$\\Data\\Idle.anm", Join({Part2(10, "SCAL", Data(1.5f)), Part2(5, "PLAY", {1})})), Part2(2, "MODE", Name("idle"))}));
  disc["data\\bee.atr"] = character("Creature", Join({mode("attack", "$\\Data\\sting.anm"), mode("Patrol", "$\\Data\\fly.anm")}));
  disc["data\\vexx.atr"] = character("Player", mode("wave", "$\\Data\\wave.anm"));
  disc["data\\level.ati"] = File({Object("Y:\\Data\\bug.atr", 1, 0, 4), Object("Y:\\Data\\bee.atr", 0, 0, 1),
                                  Object("Y:\\Data\\jinxstartpoint.atr", 3, 45, 1), Object("Y:\\Data\\vexx.atr", 8, 30, 1)});
  const auto alive = Level::Load("data\\level.atr", read, error);
  CHECK(alive && alive->objects.size() == 4 && alive->start && alive->start->position[0] == 8 && alive->start->degrees == 30);
  if (alive && alive->objects.size() == 4) {
    const auto& o = alive->objects;
    CHECK(o[0].animation.empty() && Near(Transform(o[1].place, {1, 0, 0})[0], 3)); // 4 times half the size
    CHECK(Near(Transform(o[1].place, {0, 0, 0})[1], -6)); // its model stands on the ground, below its position
    CHECK(o[1].animation == "data\\idle.anm" && o[1].animationSpeed == 1.5f && !o[1].repeats && !o[1].isVexx);
    CHECK(o[2].animation == "data\\fly.anm" && o[2].animationSpeed == 1 && o[2].repeats);
    CHECK(o[3].animation == "data\\wave.anm" && o[3].isVexx);
  }

  // What stops Vexx: the ground, and objects with the right kinds, even if nobody sees them
  const auto solid = [](std::uint8_t kind, std::uint8_t collides, std::uint8_t touches, const Bytes& more = {}) {
    return Join({Part2(8, "TYPE", {kind}), Part2(8, "COLLIDES", {collides}), Part2(8, "TOUCHES", {touches}), more});
  };
  disc["data\\wall.atr"] = Type("$\\Data\\wall.mtf", "", solid(1, 8, 0));
  disc["data\\level.ati"] = File({
      Object("Y:\\Data\\wall.atr", 1, 0, 1), Object("Y:\\Data\\wall.atr", 2, 0, 1, Part2(4, "INVISIBLE", {1})),
      Object("Y:\\Data\\tree.atr", 3, 0, 1),                                             // no kinds
      Object("Y:\\Data\\wall.atr", 4, 0, 1, Part2(8, "TOUCHES", {8})),                   // like a pickup
      Object("Y:\\Data\\wall.atr", 5, 0, 1, Part2(8, "IGNORES", {8})),
      Object("Y:\\Data\\wall.atr", 6, 0, 1, Part2(8, "A_SOFF", {128})),
      Object("Y:\\Data\\wall.atr", 7, 0, 1, Part2(10, "HIDE", Data(-1.0f))),
      Object("Y:\\Data\\wall.atr", 8, 0, 1, Part2(9, "TYPE", {4, 1})),                   // 1024: Vexx only touches it
      Object("Y:\\Data\\tree.atr", 9, 0, 1, Part2(4, "ISWORLD", {1})),
      Object("Y:\\Data\\wall.atr", 10, 0, 1, Part2(8, "COLLIDES", {0}))});               // collides with nothing
  const auto walls = Level::Load("data\\level.atr", read, error);
  CHECK(walls && walls->solids.size() == 4);
  if (walls && walls->solids.size() == 4) {
    const auto& s = walls->solids;
    CHECK(s[0].model == "data\\ground.mtf" && s[1].place[0][3] == 1 && s[2].place[0][3] == 2 && s[3].place[0][3] == 9);
  }

  // Vexx arrives at the object with the name of the entrance, or else at the usual start
  disc["data\\level.ati"] = File({Object("Y:\\Data\\jinxstartpoint.atr", 3, 45, 1), Entrance("Cellar", 4)});
  const auto arrive = [&](const std::string& entrance) {
    const auto found = Level::Load("data\\level.atr", read, error, entrance);
    return found && found->start ? found->start->position[0] : -1;
  };
  CHECK(arrive("Cellar") == 4 && arrive("Attic") == 3 && arrive("") == 3);

  // The friction of objects: their own, none if they do not say, but that of the level if they belong to the world
  const auto friction = [](float value) { return Part2(10, "FRICTION", Data(value)); };
  disc["data\\crate.atr"] = Type("$\\Data\\crate.mtf", "", solid(1, 8, 0, friction(0.5f)));
  disc["data\\level.ati"] = File({
      Object("Y:\\Data\\wall.atr", 1, 0, 1), Object("Y:\\Data\\crate.atr", 2, 0, 1), Object("Y:\\Data\\crate.atr", 3, 0, 1, Join({friction(0.75f), Part2(10, "A_MT", Data(16.0f))})),
      Object("Y:\\Data\\crate.atr", 4, 0, 1, Part2(8, "TYPE", {3})), Object("Y:\\Data\\crate.atr", 5, 0, 1, Part2(4, "ISWORLD", {1})),
      Object("Y:\\Data\\crate.atr", 6, 0, 1, friction(std::numeric_limits<float>::quiet_NaN()))});
  const auto rough = Level::Load("data\\level.atr", read, error);
  CHECK(rough && rough->solids.size() == 7);
  if (rough && rough->solids.size() == 7) {
    const float expected[] = {1, 0, 0.5f, 0.75f, 1, 1, 0};
    for (std::size_t i = 0; i < 7; ++i)
      CHECK(rough->solids[i].friction == expected[i]);
    CHECK(rough->solids[2].types == 0 && rough->solids[3].types == 16);
  }

  // All three turns: z first, then x, then y
  const auto turned = Transform(PlaceObject({0, 0, 0}, {90, 90, 90}, {1, 1, 1}), {1, 0, 0}); // x -> y -> z -> x
  CHECK(Near(turned[0], 1) && Near(turned[1], 0) && Near(turned[2], 0));
}

int main() {
  TestCompiledText();
  TestLevel();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
