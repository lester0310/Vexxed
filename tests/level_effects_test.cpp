// Tests of the effects at the start of a level, with files made here.
#include "game/level_effects.hpp"
#include "game/spares.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

using Bytes = std::vector<std::uint8_t>;

static bool Near(const Matrix& a, const Matrix& b) {
  for (std::size_t row = 0; row < 3; ++row)
    for (std::size_t column = 0; column < 4; ++column)
      if (std::fabs(a[row][column] - b[row][column]) > 0.001f)
        return false;
  return true;
}
static Matrix Moved(float x, float y, float z) { return {{{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 1, z}}}; }

// Compiled texts
static Bytes PartOf(int type, const std::string& name, const Bytes& contents) {
  Bytes out{static_cast<std::uint8_t>(0x80 | type), 0, static_cast<std::uint8_t>(contents.size() >> 8), static_cast<std::uint8_t>(contents.size()),
            static_cast<std::uint8_t>(name.size())};
  out.insert(out.end(), name.begin(), name.end());
  out.push_back(0);
  out.insert(out.end(), contents.begin(), contents.end());
  return out;
}
static Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes out;
  for (const Bytes& part : parts)
    out.insert(out.end(), part.begin(), part.end());
  return out;
}
static Bytes Str(const std::string& name, const std::string& text) {
  Bytes contents(text.begin(), text.end());
  contents.push_back(0);
  return PartOf(11, name, contents);
}
static Bytes Num(const std::string& name, std::initializer_list<int> values) {
  Bytes contents;
  for (const int value : values)
    for (int shift = 24; shift >= 0; shift -= 8)
      contents.push_back(static_cast<std::uint8_t>(static_cast<std::uint32_t>(value) >> shift));
  return PartOf(7, name, contents);
}
static Bytes Group(const std::string& name, const std::string& text, std::initializer_list<Bytes> parts) {
  Bytes contents{static_cast<std::uint8_t>(text.size())};
  contents.insert(contents.end(), text.begin(), text.end());
  contents.push_back(0);
  const Bytes inner = Join(parts);
  contents.insert(contents.end(), inner.begin(), inner.end());
  return PartOf(2, name, contents);
}
static Bytes File(char kind, std::initializer_list<Bytes> parts) {
  return Join({{1, 'a', 't', static_cast<std::uint8_t>(kind)}, Join(parts)});
}
static Bytes Setup(const Bytes& event) { return Group("LINK", "", {Group("CAUSE", "Setup", {}), Group("EVENTS", "", {event})}); }
static Bytes Spawn(const std::string& name, const Bytes& more = {}) {
  return Group("EVENT", "SpawnParticle", {Str("Name", "$\\Data\\Particle\\" + name), more});
}

// The ball of fire that carries Vexx has no model. It must wait in the level nevertheless.
static void TestWarpFireball() {
  const std::string name = "data\\actors\\devices\\warpfireball\\warpfireball.atr";
  std::map<std::string, Bytes> files;
  files["data\\l.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\l.ati")})});
  files["data\\l.ati"] = File('i', {Group("ACTOR", "Y:\\Data\\pad.atr", {
      Group("LINK", "", {Group("CAUSE", "Embarked by", {}), Group("EVENTS", "", {Group("EVENT", "SpawnActor", {Str("Actor", "Y:\\" + name)})})})})});
  files["data\\pad.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Actor")})});
  files[name] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Actor")})});
  std::string error;
  const auto level = LinkedLevel::Load("Data/l.atr", [&](const std::string& file, std::string&) -> std::optional<Bytes> {
    const auto found = files.find(file);
    return found == files.end() ? std::nullopt : std::optional(found->second);
  }, error);
  CHECK(level && level->objects.size() == 3 && level->objects[2].isSpare && level->objects[2].type->file == name);
}

// The region that makes the heart for 100 shards has a gravity in its file, but it must stay where it is.
static void TestRegionStays() {
  constexpr int kOne = 0x3F800000; // 1.0
  std::map<std::string, Bytes> files;
  files["data\\l.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\l.ati")})});
  files["data\\l.ati"] = File('i', {Group("ACTOR", "Y:\\Data\\region.atr", {}), Group("ACTOR", "Y:\\Data\\thing.atr", {})});
  const auto type = [&](const char* code) {
    Bytes gravity = Num("GRAVITY", {kOne});
    gravity[0] = static_cast<std::uint8_t>((gravity[0] & 0xE0) | 10); // a number with a point
    return File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", code), Group("ACTOR_VARIABLES", "", {gravity})})});
  };
  files["data\\region.atr"] = type("SphereRegion");
  files["data\\thing.atr"] = type("Actor");
  std::string error;
  const auto level = LinkedLevel::Load("Data/l.atr", [&](const std::string& file, std::string&) -> std::optional<Bytes> {
    const auto found = files.find(file);
    return found == files.end() ? std::nullopt : std::optional(found->second);
  }, error);
  CHECK(level && level->objects.size() == 3 && level->objects[1].type->gravity == 0 && level->objects[2].type->gravity == 1);
}

// A level gives its objects a weight and a gravity of their own. The crates of the Podling garden have 40 and 1 in their file, and the level
// sets both to 0: they stay where they stand (CBasicPhysics::ParseProperty).
static void TestOwnWeightOfAnObject() {
  const auto real = [](const char* name, float value) {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    Bytes number = Num(name, {static_cast<int>(bits)});
    number[0] = static_cast<std::uint8_t>((number[0] & 0xE0) | 10); // a number with a point
    return number;
  };
  std::map<std::string, Bytes> files;
  files["data\\l.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\l.ati")})});
  files["data\\l.ati"] = File('i', {
      Group("ACTOR", "Y:\\Data\\crate.atr", {}),
      Group("ACTOR", "Y:\\Data\\crate.atr", {Group("ACTOR_VARIABLES", "", {real("MASS", 0), real("GRAVITY", 0), real("FRICTION", 1)})}),
      Group("ACTOR", "Y:\\Data\\crate.atr", {Group("ACTOR_VARIABLES", "", {real("MASS", 5), real("GRAVITY", 2), real("ELASTICITY", 0.25f)})}),
      Group("ACTOR", "Y:\\Data\\crate.atr", {Group("ACTOR_VARIABLES", "", {real("MASS", -1)})}),
      Group("ACTOR", "Y:\\Data\\rock.atr", {}),
      Group("ACTOR", "Y:\\Data\\plant.atr", {}),
  });
  files["data\\crate.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Actor"),
      Group("ACTOR_VARIABLES", "", {real("MASS", 40), real("GRAVITY", 1), real("FRICTION", 0.1f), real("ELASTICITY", 0.5f)})})});
  files["data\\plant.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Actor"), Group("ACTOR_VARIABLES", "", {real("GRAVITY", 1)})})});
  files["data\\rock.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Actor"), Group("ACTOR_VARIABLES", "", {real("MASS", 0), real("GRAVITY", 1)})})});
  std::string error;
  const auto level = LinkedLevel::Load("Data/l.atr", [&](const std::string& file, std::string&) -> std::optional<Bytes> {
    const auto found = files.find(file);
    return found == files.end() ? std::nullopt : std::optional(found->second);
  }, error);
  CHECK(level && level->objects.size() == 7);
  if (!level || level->objects.size() != 7)
    return;
  const auto& objects = level->objects;
  // As its type
  CHECK(objects[1].Mass() == 40 && objects[1].Gravity() == 1 && objects[1].Friction() == 0.1f && objects[1].Elasticity() == 0.5f && objects[1].Weight() == 40);
  // The weight 0 means that nothing moves it: it does not fall and does not weigh on what carries it
  CHECK(objects[2].Mass() == LinkedLevel::kImmovable && objects[2].Gravity() == 0 && objects[2].Friction() == 1 && objects[2].Weight() == 0);
  // Its own values; what the level leaves out stays that of the type
  CHECK(objects[3].Mass() == 5 && objects[3].Gravity() == 2 && objects[3].Elasticity() == 0.25f && objects[3].Friction() == 0.1f);
  // Below 0: it has no weight, so it does not fall
  CHECK(objects[4].Mass() == 0 && objects[4].Gravity() == 0);
  // The same holds for the file of a type, and for one that gives no weight at all
  CHECK(objects[5].Mass() == LinkedLevel::kImmovable && objects[5].Gravity() == 0);
  CHECK(objects[6].Mass() == LinkedLevel::kImmovable && objects[6].Gravity() == 0 && objects[6].type->gravity == 1);
}

// CPartInfo::ParseProperty: the number FLAG of a shape, and which shapes his blows can hit.
static void TestFlagsOfShapes() {
  using L = LinkedLevel;
  CHECK(L::ShapeFlags(0) == 0x78 && L::ShapeFlags(4) == 0x7C);                       // everything
  CHECK((L::ShapeFlags(1) & (L::kStopsAtLevel | L::kMeetsObjects | L::kFeelsBlows)) == (L::kMeetsObjects | L::kFeelsBlows)); // not the level
  CHECK((L::ShapeFlags(2) & (L::kStopsAtLevel | L::kMeetsObjects | L::kFeelsBlows)) == L::kStopsAtLevel);                 // the level alone
  CHECK((L::ShapeFlags(16) & L::kFeelsBlows) == 0 && (L::ShapeFlags(24) & L::kFeelsBlows) == 0 && (L::ShapeFlags(64) & L::kFeelsBlows) != 0);

  const auto reals = [](const char* name, std::initializer_list<float> values) {
    Bytes contents;
    for (const float value : values) {
      std::uint32_t bits;
      std::memcpy(&bits, &value, sizeof bits);
      for (int shift = 24; shift >= 0; shift -= 8)
        contents.push_back(static_cast<std::uint8_t>(bits >> shift));
    }
    Bytes number = PartOf(7, name, contents);
    number[0] = static_cast<std::uint8_t>((number[0] & 0xE0) | 10); // numbers with a point
    return number;
  };
  const auto ball = [&](int flag, float size) {
    return Group("COLL", "", {Str("TYPE", "S"), reals("SIZE", {size, size, size}), reals("POS", {0, 0, 0}), Group("PRPS", "", {Num("FLAG", {flag})})});
  };
  std::map<std::string, Bytes> files;
  files["data\\l.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\l.ati")})});
  files["data\\l.ati"] = File('i', {Group("ACTOR", "Y:\\Data\\thing.atr", {})});
  files["data\\thing.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Creature"), Group("ACTOR_VARIABLES", "", {reals("HEALTH", {3})}),
      Group("COLS", "", {ball(0, 2), ball(1, 4), ball(2, 6), ball(16, 8), ball(24, 10)})})});
  std::string error;
  const auto level = LinkedLevel::Load("Data/l.atr", [&](const std::string& file, std::string&) -> std::optional<Bytes> {
    const auto found = files.find(file);
    return found == files.end() ? std::nullopt : std::optional(found->second);
  }, error);
  CHECK(level && level->objects.size() == 2);
  if (!level || level->objects.size() != 2)
    return;
  // The one that does everything and the one that does not stop at the level; not the three that blows go through.
  const auto& targets = level->objects[1].type->targets;
  CHECK(targets.size() == 2 && targets[0].radius == 1 && targets[1].radius == 2);
}

static void TestLevel() {
  std::map<std::string, Bytes> files;
  files["data\\l.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\l.ati"), Group("LINKS", "", {Setup(Spawn("level.eff"))})})});
  files["data\\l.ati"] = File('i', {
      Group("ACTOR", "Y:\\Data\\lamp.atr", {Num("Id", {5}), Str("Name", "Lamp"), Num("PathId", {7}), Num("Pos", {10, 0, 0}), Num("Rot", {0, 90, 0}),
                                            Setup(Spawn("own.eff", Join({Num("eD", {2}), Num("eR", {-1}), Num("AR", {3})})))}),
      Group("ACTOR", "Y:\\Data\\box.atr", {Num("Pos", {1, 2, 3}), Setup(Spawn("far.par", Join({Num("TargetId", {5}), Str("HPName", "top")}))),
                                           Setup(Spawn("nowhere.eff", Num("TargetId", {99}))), Setup(Spawn("vexx.eff", Num("eS", {2}))),
                                           Group("ACTOR_VARIABLES", "", {Num("Hide", {-1})}),
                                           Group("LINK", "", {Group("CAUSE", "Died", {}), Group("EVENTS", "", {Spawn("later.eff")})})}),
      Group("ACTOR", "Y:\\Data\\missing.atr", {}),
      Group("ACTOR", "Y:\\Data\\group.atr", {Num("Pos", {100, 0, 0}), Num("Scale", {2, 2, 2})}),
      Group("PATH", "Lift", {Num("Id", {7}), Str("Type", "Loop"), Group("NODES", "", {Group("NODE", "", {Num("Pos", {0, 0, 0}), Num("Time", {2})}),
                                                                                    Group("NODE", "", {Num("Pos", {0, 9, 0}), Num("Time", {2})})})})});
  files["data\\lamp.atr"] = File('r', {Group("ACTOR", "", {
      Group("HotPs", "", {Group("HotP", "Side", {}), Group("HotP", "Top", {Num("Bone", {-1}), Num("Pos", {0, 0, 4})})}),
      Group("LINKS", "", {Setup(Spawn("type.eff", Join({Num("HPX", {1}), Num("FollowActor", {1}), Num("OffsetRelative", {1})})))})})});
  files["data\\box.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "Actor"), Str("ACTOR_MESH", "Y:\\Data\\box.mtf"),
      Group("ACTOR_VARIABLES", "", {Num("TYPE", {257}), Num("COUNTERS", {3}), Num("HEALTH", {2})}),
      Group("MODES", "", {Group("MODE", "Open", {Group("ANIM", "", {Str("ANIM_FILE", "Y:\\Data\\open.jan"), Num("PLAY", {1})})}), Group("MODE", "Shut", {})}),
      PartOf(12, "USERMODES", {0, 4, 's', 'h', 'u', 't', 0, 0, 6, 'A', 'c', 't', 'i', 'v', 'e', 0})})});
  files["data\\group.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\group.ati")})});
  files["data\\group.ati"] = File('i', {Group("ACTOR", "Y:\\Data\\box.atr", {Num("Pos", {3, 0, 0}), Setup(Spawn("inner.eff"))})});
  const auto read = [&](const std::string& name, std::string& error) -> std::optional<Bytes> {
    if (const auto file = files.find(name); file != files.end())
      return file->second;
    error = "missing";
    return std::nullopt;
  };

  std::string error;
  const auto level = LinkedLevel::Load("Data/l.atr", read, error);
  CHECK(level && level->objects.size() == 5);
  if (!level)
    return;
  const auto effects = SetupEffects(*level);
  CHECK(effects.size() == 6);
  if (effects.size() != 6)
    return;
  CHECK(effects[0].file == "data\\particle\\level.eff" && effects[0].target == 0);
  CHECK(effects[1].file == "data\\particle\\own.eff" && effects[1].target == 1 && effects[1].delay == 2 && effects[1].repeats == -1);
  CHECK(effects[1].atEnd == EffectStart::AtEnd::Leave && !effects[1].follows && effects[1].IsShown(*level));
  CHECK(Near(PlaceEffect(effects[1], *level), Moved(10, 0, 0)));
  CHECK(effects[2].file == "data\\particle\\type.eff" && effects[2].hotPoint == 1 && effects[2].MustMove());
  CHECK(Near(PlaceEffect(effects[2], *level), PlaceObject({14, 0, 0}, {0, 90, 0}, {1, 1, 1})));
  CHECK(effects[3].source == 2 && effects[3].target == 1 && effects[3].hotPoint == 1 && Near(PlaceEffect(effects[3], *level), Moved(14, 0, 0)));
  CHECK(effects[4].target == LinkedLevel::kNone && effects[4].targetKind == LinkTarget::Player);
  CHECK(!level->objects[2].showsEffects && level->objects[2].hiddenFor == -1 && level->objects[4].hiddenFor == 0);
  const auto& box = *level->objects[2].type;
  CHECK(box.code == "Actor" && box.kinds == 257 && box.counters == 3 && box.health == 2 && box.modes.size() == 3);
  if (box.modes.size() == 3)
    CHECK(box.modes[0].name == "Open" && box.modes[0].animation == "data\\open.jan" && !box.modes[0].repeats && box.modes[1].animation.empty() &&
          box.modes[2].name == "Active"); // "shut" is there already
  CHECK(level->objects[4].position[0] == 106 && level->objects[4].scale[1] == 2);
  // Level gives the same numbers to the objects, also after one whose type is missing.
  const auto shown = Level::Load("Data/l.atr", read, error);
  CHECK(shown && shown->objects.size() == 1 && shown->objects[0].number == 4 && shown->laterObjects.size() == 1 && shown->laterObjects[0].number == 2);
  CHECK(effects[5].file == "data\\particle\\inner.eff" && Near(PlaceEffect(effects[5], *level), Moved(106, 0, 0)));
  CHECK(level->FindTargets(LinkTarget::Named, 0, "LAMP", 0).size() == 1 && level->FindById(0) == LinkedLevel::kNone);

  CHECK(level->paths.size() == 1 && level->objects[1].pathId == 7 && level->objects[2].pathId == 0);
  CHECK(level->FindPath(7) && level->FindPath("LIFT") == level->FindPath(7) && !level->FindPath(0) && !level->FindPath("Other"));

  // Damaged files
  for (const std::string name : {"data\\l.atr", "data\\l.ati", "data\\lamp.atr"}) {
    const Bytes good = files[name];
    for (std::size_t size = 0; size < good.size(); ++size) {
      files[name] = Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size));
      if (const auto part = LinkedLevel::Load("data\\l.atr", read, error))
        for (const EffectStart& effect : SetupEffects(*part))
          static_cast<void>(PlaceEffect(effect, *part));
    }
    for (std::size_t i = 0; i < good.size(); ++i) {
      files[name] = good;
      files[name][i] ^= 0xFF;
      if (const auto part = LinkedLevel::Load("data\\l.atr", read, error))
        for (const EffectStart& effect : SetupEffects(*part))
          static_cast<void>(PlaceEffect(effect, *part));
    }
    files[name] = good;
  }
  files["data\\group.ati"] = File('i', {Group("ACTOR", "Y:\\Data\\group.atr", {})}); // contains itself
  CHECK(!LinkedLevel::Load("data\\l.atr", read, error));
}

static void TestSensors() {
  std::map<std::string, Bytes> files;
  files["data\\l.atr"] = File('r', {Group("ACTOR", "", {Str("ACTORINSTANCES", "Y:\\Data\\l.ati")})});
  files["data\\l.ati"] = File('i', {
      Group("ACTOR", "Y:\\Data\\near.atr", {Num("Pos", {0, 0, 0})}),
      Group("ACTOR", "Y:\\Data\\near.atr", {Num("Pos", {0, 0, 0}), Group("ACTOR_VARIABLES", "", {Num("IgnoreHeightDelta", {0}), Num("MinRadius", {20}), Num("Invert", {1})})}),
      Group("ACTOR", "Y:\\Data\\line.atr", {Num("Pos", {0, 0, 0})})});
  files["data\\near.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "ProximityMonitor"), Group("ACTOR_VARIABLES", "", {Num("IgnoreHeightDelta", {1})})})});
  files["data\\line.atr"] = File('r', {Group("ACTOR", "", {Str("ACTOR_CODE", "LineMonitor")})});
  const auto read = [&](const std::string& name, std::string&) -> std::optional<Bytes> {
    const auto file = files.find(name);
    return file == files.end() ? std::nullopt : std::optional(file->second);
  };
  std::string error;
  const auto level = LinkedLevel::Load("Data/l.atr", read, error);
  CHECK(level && level->objects.size() == 4);
  if (!level || level->objects.size() != 4)
    return;
  using Kind = SensorSettings::Kind;
  const SensorSettings &usual = level->objects[1].sensor, &own = level->objects[2].sensor;
  CHECK(level->objects[0].sensor.kind == Kind::None && level->objects[3].sensor.kind == Kind::Along);
  CHECK(usual.kind == Kind::Near && usual.ignoresHeight && !usual.isInverted && usual.leastRadius == 0);
  CHECK(own.kind == Kind::Near && !own.ignoresHeight && own.isInverted && own.leastRadius == 20);
}

static void TestPlaces() {
  const Matrix object = PlaceObject({10, 0, 0}, {0, 90, 0}, {2, 2, 2});
  const Matrix point = Moved(5, 6, 7);
  EffectStart effect;
  effect.offset = {0, 0, 1};
  effect.degrees = {90, 0, 0};
  CHECK(Near(PlaceEffect(effect, object, nullptr), Moved(10, 0, 0)) && Near(PlaceEffect(effect, object, &point), Moved(5, 6, 7)));
  effect.isRelative = true;
  CHECK(Near(PlaceEffect(effect, object, nullptr), object) && Near(PlaceEffect(effect, object, &point), point));
  effect.usesOffset = true;
  const Matrix turn = PlaceObject({0, 0, 0}, {90, 0, 0}, {1, 1, 1});
  Matrix wanted = Multiply(turn, object);
  wanted[0][3] = 12, wanted[1][3] = 0, wanted[2][3] = 0;
  CHECK(Near(PlaceEffect(effect, object, nullptr), wanted) && Near(PlaceEffect(effect, object, &point), wanted));
  effect.follows = true;
  CHECK(Near(PlaceEffect(effect, object, nullptr), Multiply(object, PlaceObject({0, 0, 1}, {90, 0, 0}, {1, 1, 1}))));
  effect.isRelative = false;
  CHECK(Near(PlaceEffect(effect, object, nullptr), PlaceObject({10, 0, 1}, {90, 0, 0}, {1, 1, 1})));
  effect.follows = false;
  CHECK(Near(PlaceEffect(effect, object, nullptr), PlaceObject({10, 0, 1}, {90, 0, 0}, {1, 1, 1})));
  CHECK(Near(PlaceEffect(effect, object, &point), point));
}

static void TestBone() {
  LinkedLevel::Type type;
  type.isCharacter = true;
  type.ground = -1;
  type.hotPoints = {{"Hand", "hand", 0, {1, 0, 0}}};
  Character character;
  character.bones.resize(1);
  const float half = std::sqrt(0.5f);
  character.bones[0].restTurn = {0, half, 0, half}; // 90 degrees around y
  character.bones[0].restMove = {-2, 0, 0};
  // At rest, the bone is at x = 2 and has the opposite turn, so its x goes along z. The body is moved by 5 upwards, without a turn.
  CHECK(Near(PlaceHotPoint(type, 0, Moved(0, 0, 10), &character, {Moved(0, 5, 0)}), Moved(2, 4, 11)));
  CHECK(Near(PlaceHotPoint(type, 0, Moved(0, 0, 10)), Moved(1, -1, 10)));
  CHECK(Near(PlaceHotPoint(type, 7, Moved(0, 0, 10)), kNoChange));
}

static void TestDarbysMessages() {
  const auto link = [](const char* file) {
    return Group("LINK", "", {Group("CAUSE", "History", {Str("hstf", file), Num("itm", {20}), Num("val", {1})}),
                              Group("EVENTS", "", {Group("EVENT", "jmsg", {Num("w_tmn", {22})})})});
  };
  const auto close = [](const char* level) { // when the text is over
    return Group("LINK", "", {Group("CAUSE", "Vmsg", {Num("s", {0})}), Group("EVENTS", "", {Group("EVENT", "Level", {Num("do", {1024}), Str("ln", level)})})});
  };
  const Bytes data = File('r', {Group("ACTOR", "", {Group("LINKS", "", {link("$\\Data\\History\\Game.hst"), link("$\\Data\\History\\Darbyhead.hst"),
                                                                       close("$/Data/Levels/huds\\DarbyPopupHead\\DarbyPopupHead.atr"),
                                                                       close("$/Data/Levels/frontend\\pause_screen\\pause_screen.atr")})})});
  const auto named = [](const char* name) {
    return Group("LINK", "", {Group("CAUSE", "Name", {Str("name", name)}), Group("EVENTS", "", {Group("EVENT", "Play sound", {Num("a", {1})})})});
  };
  const Bytes music = File('r', {Group("ACTOR", "", {Group("LINKS", "", {named("PlayMusic"), named("StopMusic"), named("LetterBoxOn")})})});
  LinkedLevel withMusic; // the levels of the Xbox look for "admin"
  withMusic.AddDarbysMessages([&](const std::string&, std::string&) { return std::optional(music); });
  CHECK(withMusic.objects.size() == 1 && withMusic.objects[0].type->links.links.All().size() == 2);
  CHECK(withMusic.FindTargets(vexxed::LinkTarget::Named, 0, "admin", 0).size() == 1);

  LinkedLevel level;
  level.AddDarbysMessages([](const std::string&, std::string&) { return std::optional<Bytes>(); });
  CHECK(level.objects.empty());
  level.AddDarbysMessages([&](const std::string& name, std::string&) {
    return name.ends_with("\\autospawnadministrator.atr") ? std::optional(data) : std::nullopt;
  });
  CHECK(level.objects.size() == 1 && level.objects[0].type->links.links.All().size() == 2);
}

// What events of the levels make, compared with the files of the disc on 2027-01-01
static void TestSpares() {
  CHECK(CountSpares("data\\actors\\devices\\cannon\\cannonball\\cannonball.atr", 1) > 1);
  CHECK(CountSpares(LinkedLevel::kHeldGlow, 1) == 2);                       // one for each hand
  CHECK(CountSpares("data\\actors\\x\\breathing_sphere\\breathing_sphere.atr", 4) == 12); // each place has its own
  CHECK(CountSpares("data\\actors\\x\\unknown\\unknown.atr", 4) == 0);
}

int main() {
  TestDarbysMessages();
  TestSensors();
  TestLevel();
  TestWarpFireball();
  TestRegionStays();
  TestFlagsOfShapes();
  TestOwnWeightOfAnObject();
  TestPlaces();
  TestBone();
  TestSpares();
  std::printf(failures == 0 ? "ok\n" : "%d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
