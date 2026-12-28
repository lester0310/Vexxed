// Tests of the particle effects that run, with files made here.
#include "particles/particle_world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float range = 0.001f) { return std::abs(a - b) <= range; }

static std::string Text(bool value) { return value ? "\"TRUE\" " : "\"FALSE\" "; }
static std::string Text(float value) { return std::to_string(value) + ", "; }
static std::string Text(const Vector& v) { return Text(v[0]) + Text(v[1]) + Text(v[2]); }

// The settings that the tests use; the others are written with values that do nothing.
struct Settings {
  float speed = 1, lifetime = 0;
  bool follows = false, waits = false, invisible = false;
  std::string align = "SCREEN", play = "LOOP", anchor = "CENTER", blend = "ADD", order = "DRAWORDER_SORTED";
  float pictures = 0;
  Vector scale{1, 1, 1}, endScale{-1, -1, -1};
  bool physics = false;
  Vector velocity{}, acceleration{}, turn{};
  std::string x, y, alpha;
  float fadeOut = 0, fadeIn = 0, gravity = 0;
  std::string pick = "ONE";
  float far = 0;
  int frames = 1, sheet = 1;
  bool simple = false;
  std::string links; // the parts LINK
  bool addSourceVelocity = false;
};

static std::string Write(const Settings& s) {
  const auto quoted = [](const std::string& text) { return '"' + text + "\" "; };
  std::string out = "*PARTDEF = \n{\n\"FALSE\" 3, 200, 100, 50, 255, " + Text(s.speed) + "0.0, 0, 0, " + Text(s.lifetime) + "0.0, ";
  out += Text(s.follows) + Text(false) + Text(s.lifetime > 0) + Text(s.waits) + Text(false) + Text(false) + Text(true) + Text(false) + Text(false) +
         Text(false) + Text(s.invisible) + Text(true);
  out += "1.0, 0.0, 0.0, 0, " + quoted(s.align) + "\"smoke.tga\" " + quoted(s.play) + Text(s.pictures) + Text(true) + Text(false);
  out += Text(s.scale) + Text(Vector{}) + Text(false) + Text(false) + Text(false) + quoted(s.anchor) + quoted(s.blend) + Text(s.physics);
  out += Text(s.velocity) + Text(Vector{}) + "-1.0, " + Text(s.acceleration) + Text(s.turn);
  for (int i = 0; i < 4; ++i)
    out += Text(Vector{});
  out += "-1.0, " + Text(s.addSourceVelocity) + "\"\" " + quoted(s.x) + quoted(s.y) + "\"\" \"\" \"\" \"\" \"\" \"\" \"\" " + quoted(s.alpha) + Text(false) + "\"\" ";
  out += "0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, " + Text(false) + Text(Vector{1, 1, 1}) + Text(Vector{}) + Text(Vector{}) + Text(Vector{}) + "0.0, \"\" ";
  out += Text(s.fadeOut) + Text(s.fadeIn) + Text(false) + Text(s.gravity) + "0.0,\n*LINKS = \n{\n" + s.links + "}\n*LINKSEND = \"\"\n\"\" \"\" \"\" ";
  out += quoted(s.pick) + "\"LINEAR\" \"NONE\" 0.0, 0.0, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, " + quoted(s.order);
  out += "1.0, 1.0, 0.0, " + Text(s.far) + "0.0, 0.0, 0.0, 0, 0, " + Text(s.endScale) + "1.0, " + Text(s.simple) + Text(false) + Text(false) + Text(false);
  return out + std::to_string(s.frames) + ", " + std::to_string(s.sheet) + ", 0.0, " + Text(true) + "0,\n}\n";
}

struct EmitterSettings {
  int total = 0, alive = 0, points = 0;
  std::string shape = "POINT";
  float delay = 0, first = 0;
  Vector size{};
  std::string emits = "child";
  bool particle = true;
};

static std::string Write(const EmitterSettings& s) {
  return "*EMITDEF = \n{\n" + std::to_string(s.total) + ", \"" + s.shape + "\" " + Text(false) + Text(false) + Text(s.delay) + Text(s.first) + "0.0, " +
         Text(false) + Text(s.size) + "0.0, 0.0, " + Text(false) + Text(Vector{1, 1, 1}) + Text(Vector{}) + Text(Vector{}) + "0.0, 0.0, " +
         Text(s.particle) + '"' + s.emits + "\" 0.0, 0.0, " + std::to_string(s.alive) + ", " + std::to_string(s.points) + ", " + Text(true) + "\n}\n";
}

static std::string Item(const std::string& particle, const std::string& emitter, const Vector& move = {}) {
  return '"' + particle + "\" \"" + emitter + "\" " + Text(true) + Text(Vector{1, 1, 1}) + Text(Vector{}) + Text(move);
}

// Files, a library and a world. The camera is at (0, 0, 10) and looks at the middle.
struct Stage {
  std::map<std::string, std::string> files;
  ParticleLibrary library;
  ParticleWorld world{library};
  ParticleWorld::Camera camera;
  std::string error;
  int reads = 0;

  Stage() {
    camera.view[2][3] = -10;
    camera.position = {0, 0, 10};
  }
  void Add(const std::string& name, const std::string& text) { files["data\\particle\\" + name] = text; }
  std::size_t Load(const std::string& name) {
    return library.Load(name, [this](const std::string& file, std::string& problem) -> std::optional<std::vector<std::uint8_t>> {
      ++reads;
      const auto found = files.find(file);
      if (found == files.end()) {
        problem = file + " is not there";
        return std::nullopt;
      }
      return std::vector<std::uint8_t>(found->second.begin(), found->second.end());
    }, error);
  }
  ParticleWorld::Handle Start(const std::string& name, const Matrix& place = kNoChange) {
    const std::size_t effect = Load(name);
    if (effect == ParticleLibrary::kNone)
      std::printf("%s\n", error.c_str());
    CHECK(effect != ParticleLibrary::kNone);
    return world.Start(effect, place);
  }
  void Run(float seconds, float step = 1.0f / 64) {
    for (float at = 0; at < seconds - step / 2; at += step)
      world.Update(step, camera);
  }
  Vector Middle(std::size_t i = 0) {
    const auto& quads = world.Quads();
    CHECK(i < quads.size());
    if (i >= quads.size())
      return {};
    return (quads[i].corners[0] + quads[i].corners[2]) * 0.5f;
  }
};

static Matrix At(float x, float y, float z) { return {{{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 1, z}}}; }

static void TestLibrary() {
  Stage stage;
  stage.Add("child.parx", Write(Settings{.frames = 9, .sheet = 4}));
  stage.Add("many.emi", Write(EmitterSettings{.total = 3}));
  stage.Add("all.eff", "*EFFECT = \n{\n2,\n" + Item("Child", "many") + Item("child", "") + "2.0\n}\n");
  stage.Add("broken.eff", "*EFFECT = \n{\n1,\n" + Item("missing", "") + "2.0\n}\n");
  // An emitter that emits its own effect does not lead to endless reading.
  stage.Add("self.emi", Write(EmitterSettings{.delay = 0.5f, .emits = "self", .particle = false}));
  stage.Add("self.eff", "*EFFECT = \n{\n1,\n" + Item("child", "self") + "0.0\n}\n");
  const std::size_t all = stage.Load("Data\\Particle\\ALL.eff");
  CHECK(all != ParticleLibrary::kNone && stage.Load("all.eff") == all && stage.reads == 3);
  if (all == ParticleLibrary::kNone)
    return;
  const auto& effect = stage.library.Effects()[all];
  CHECK(effect.items.size() == 2 && effect.items[0].kind == effect.items[1].kind && effect.items[0].emitter != ParticleLibrary::kNone && effect.radius == 2);
  CHECK(stage.library.Pictures().size() == 3 && stage.library.Pictures()[0] == ParticleTextureFile("smoke.tga", 1)); // 9 pictures, 4 in each
  CHECK(stage.Load("broken.eff") == ParticleLibrary::kNone && !stage.error.empty());
  CHECK(stage.Load("missing") == ParticleLibrary::kNone && stage.Load("missing.eff") == ParticleLibrary::kNone);
  CHECK(stage.world.Start(ParticleLibrary::kNone, kNoChange) == 0);
  stage.Start("self.eff");
  stage.Run(20);
  CHECK(stage.world.Count() > 5 && stage.world.Count() <= 4096);
}

static void TestRectangle() {
  Stage stage;
  stage.Add("one.parx", Write(Settings{.scale = {4, 2, 0.5f}, .frames = 4, .sheet = 4}));
  stage.Start("one", At(1, 2, 3));
  stage.Run(0.1f);
  const auto& quads = stage.world.Quads();
  CHECK(quads.size() == 1);
  if (quads.size() != 1)
    return;
  const auto& quad = quads[0];
  CHECK((quad.corners[0] == Vector{0, 1.5f, 3}) && (quad.corners[1] == Vector{2, 1.5f, 3}) && (quad.corners[2] == Vector{2, 2.5f, 3}) &&
        (quad.corners[3] == Vector{0, 2.5f, 3}));
  CHECK((quad.color == Particle::Color{200, 100, 50, 255}) && quad.left == 0 && quad.right == 0.5f && quad.bottom == 0.5f);
  CHECK(quad.blend == Particle::Blend::Add && quad.order == Particle::DrawOrder::Sorted);
  // The camera turns, and the picture with it.
  stage.camera.view = Multiply(At(0, 0, -10), AroundY(1.5707963f));
  stage.camera.position = {-10, 0, 0};
  stage.Run(0.1f);
  const auto& turned = stage.world.Quads();
  CHECK(turned.size() == 1 && Near(turned[0].corners[0][0], 1) && Near(turned[0].corners[1][0], 1) && !Near(turned[0].corners[0][2], turned[0].corners[1][2]));
}

static void TestMovement() {
  Stage stage;
  stage.Add("falls.parx", Write(Settings{.physics = true, .velocity = {2, 10, 0}, .gravity = 1}));
  stage.Add("formula.parx", Write(Settings{.speed = 2, .x = "t*3", .y = "sin(t*90)"}));
  stage.Add("simple.parx", Write(Settings{.physics = true, .velocity = {0, 1, 0}, .simple = true}));
  stage.Start("falls");
  stage.Run(1);
  Vector at = stage.Middle();
  CHECK(Near(at[0], 2) && Near(at[1], 10 - 9.81f / 2, 0.01f) && Near(at[2], 0));
  // The same with other steps
  Stage slow;
  slow.files = stage.files;
  slow.Start("falls");
  slow.Run(1, 0.25f);
  CHECK(Near(slow.Middle()[1], at[1], 0.01f));

  Stage formula;
  formula.files = stage.files;
  formula.Start("formula", At(0, 5, 0));
  formula.Run(0.5f);
  at = formula.Middle();
  CHECK(Near(at[0], 3) && Near(at[1], 6));

  Stage simple;
  simple.files = stage.files;
  simple.Start("simple", Multiply(At(0, 5, 0), AroundZ(1.5707963f)));
  simple.Run(1);
  at = simple.Middle();
  CHECK(Near(at[0], -1) && Near(at[1], 5));
}

static void TestLifetime() {
  Stage stage;
  stage.Add("short.parx", Write(Settings{.lifetime = 1, .scale = {2, 2, 1}, .endScale = {0, -1, -1}, .fadeOut = 0.5f, .fadeIn = 0.25f}));
  const auto handle = stage.Start("short");
  stage.Run(0.125f);
  CHECK(stage.world.Quads().size() == 1 && stage.world.Quads()[0].color[3] == 127);
  stage.Run(0.375f);
  const auto& middle = stage.world.Quads();
  CHECK(middle.size() == 1 && middle[0].color[3] == 255 && Near(middle[0].corners[1][0] - middle[0].corners[0][0], 1) &&
        Near(middle[0].corners[3][1] - middle[0].corners[0][1], 2));
  stage.Run(0.25f);
  CHECK(stage.world.Quads().size() == 1 && stage.world.Quads()[0].color[3] == 127 && stage.world.Exists(handle));
  stage.Run(0.3f);
  CHECK(!stage.world.Exists(handle) && stage.world.Count() == 0 && stage.world.Quads().empty());
  // The place in the memory is used again, but the old handle does not lead to the new effect.
  const auto next = stage.Start("short");
  CHECK(next != handle && stage.world.Exists(next) && !stage.world.Exists(handle));
  stage.world.Remove(handle);
  CHECK(stage.world.Exists(next));
  stage.world.Remove(next);
  CHECK(stage.world.Count() == 0);
}

static void TestPictures() {
  Stage stage;
  stage.Add("loop.parx", Write(Settings{.pictures = 4, .frames = 4, .sheet = 4}));
  stage.Add("once.parx", Write(Settings{.play = "ONCE", .pictures = 4, .frames = 4, .sheet = 1}));
  stage.Start("loop");
  stage.Run(0.3f);
  CHECK(stage.world.Quads().size() == 1 && stage.world.Quads()[0].left == 0.5f && stage.world.Quads()[0].top == 0);
  stage.Run(0.25f);
  CHECK(stage.world.Quads()[0].left == 0 && stage.world.Quads()[0].top == 0.5f);
  stage.Run(0.5f);
  CHECK(stage.world.Quads()[0].left == 0 && stage.world.Quads()[0].top == 0);
  Stage once;
  once.files = stage.files;
  const auto handle = once.Start("once");
  once.Run(0.55f);
  CHECK(once.world.Quads().size() == 1 && once.world.Quads()[0].picture == 2);
  once.Run(0.6f);
  CHECK(!once.world.Exists(handle));
}

static void TestEmitter() {
  Stage stage;
  stage.Add("child.parx", Write(Settings{.lifetime = 1}));
  stage.Add("base.parx", Write(Settings{.waits = true, .invisible = true}));
  stage.Add("line.emi", Write(EmitterSettings{.points = 5, .shape = "LINE", .delay = 0.25f, .first = 0.5f, .size = {8, 0, 0}}));
  stage.Add("once.emi", Write(EmitterSettings{.total = 6}));
  stage.Add("few.emi", Write(EmitterSettings{.alive = 2, .delay = 0.125f}));
  for (const char* name : {"line", "once", "few"})
    stage.Add(std::string(name) + ".eff", "*EFFECT = \n{\n1,\n" + Item("base", name, {0, 1, 0}) + "0.0\n}\n");

  const auto line = stage.Start("line.eff", At(0, 1, 0));
  stage.Run(0.4f);
  CHECK(stage.world.Quads().empty() && stage.world.Count() == 1);
  stage.Run(0.725f); // at 0.5, 0.75 and 1
  CHECK(stage.world.Quads().size() == 3);
  float sum = 0;
  for (std::size_t i = 0; i < stage.world.Quads().size(); ++i) {
    CHECK(Near(stage.Middle(i)[1], 2));
    sum += stage.Middle(i)[0];
  }
  CHECK(Near(sum, 0 + 2 + 4));
  // Ending lets the particles live on, and then the effect is gone.
  stage.world.End(line);
  // Hidden, together with those that it has started
  stage.world.Show(line, false);
  CHECK(stage.world.Quads().empty() && stage.world.Exists(line));
  stage.world.Show(line, true);
  stage.Run(0.25f);
  CHECK(stage.world.Exists(line) && !stage.world.Quads().empty());
  stage.Run(1.5f);
  CHECK(!stage.world.Exists(line) && stage.world.Count() == 0);

  // All at once; the effect ends with the last particle.
  const auto once = stage.Start("once.eff");
  stage.Run(0.5f);
  CHECK(stage.world.Quads().size() == 6);
  stage.Run(1);
  CHECK(!stage.world.Exists(once));

  stage.Start("few.eff");
  stage.Run(0.75f);
  CHECK(stage.world.Quads().size() == 2);
}

static void TestFollowing() {
  Stage stage;
  stage.Add("moving.parx", Write(Settings{.lifetime = 5, .physics = true, .velocity = {1, 0, 0}}));
  stage.Add("follows.parx", Write(Settings{.follows = true}));
  stage.Add("stays.parx", Write(Settings{.x = "5"}));
  stage.Add("both.eff", "*EFFECT = \n{\n3,\n" + Item("moving", "") + Item("follows", "", {0, 1, 0}) + Item("stays", "", {0, 2, 0}) + "0.0\n}\n");
  const auto handle = stage.Start("both.eff");
  stage.Run(2);
  CHECK(stage.world.Quads().size() == 3);
  bool sawFollowing = false, sawStaying = false;
  for (std::size_t i = 0; i < stage.world.Quads().size(); ++i) {
    const Vector at = stage.Middle(i);
    sawFollowing |= Near(at[0], 2) && Near(at[1], 1);
    sawStaying |= Near(at[0], 5) && Near(at[1], 2);
  }
  CHECK(sawFollowing && sawStaying);
  // The others go with the first.
  stage.Run(4);
  CHECK(!stage.world.Exists(handle) && stage.world.Count() == 0);
  // A place that moves
  Stage carried;
  carried.files = stage.files;
  const auto one = carried.Start("follows");
  carried.Run(0.1f);
  carried.world.Move(one, At(3, 0, 0));
  carried.Run(0.1f);
  CHECK(Near(carried.Middle()[0], 3));
  // Whoever starts an effect can let it follow, whatever its own settings say.
  Stage held;
  held.files = stage.files;
  const auto left = held.Start("moving");
  const auto taken = held.world.Start(held.Load("moving"), kNoChange, true);
  held.Run(1);
  held.world.Move(left, At(0, 3, 0));
  held.world.Move(taken, At(0, 5, 0));
  held.Run(1);
  CHECK(held.world.Quads().size() == 2);
  float high = 0, sum = 0;
  for (std::size_t i = 0; i < held.world.Quads().size(); ++i) {
    high = std::max(high, held.Middle(i)[1]);
    sum += held.Middle(i)[1];
    CHECK(Near(held.Middle(i)[0], 2));
  }
  CHECK(Near(high, 5) && Near(sum, 5));
}

// What follows something moves with it. It must not take its speed as well, or it flies away.
static void TestSpeedOfFollowing() {
  Stage stage;
  stage.Add("moving.parx", Write(Settings{.lifetime = 5, .physics = true, .velocity = {1, 0, 0}}));
  for (const bool follows : {true, false})
    stage.Add(follows ? "with.parx" : "without.parx", Write(Settings{.follows = follows, .physics = true, .addSourceVelocity = true}));
  stage.Add("both.eff", "*EFFECT = \n{\n3,\n" + Item("moving", "") + Item("with", "", {0, 1, 0}) + Item("without", "", {0, 2, 0}) + "0.0\n}\n");
  const auto handle = stage.Start("both.eff");
  stage.Run(2);
  CHECK(stage.world.Quads().size() == 3);
  for (std::size_t i = 0; i < stage.world.Quads().size(); ++i)
    CHECK(Near(stage.Middle(i)[0], 2));
  // Ending waits for the particles of an emitter, and these have no lifetime. Removing does not wait; an object that changes its mode needs that.
  stage.Add("base.parx", Write(Settings{.waits = true, .invisible = true}));
  stage.Add("one.emi", Write(EmitterSettings{.total = 1, .emits = "with"}));
  stage.Add("endless.eff", "*EFFECT = \n{\n1,\n" + Item("base", "one") + "0.0\n}\n");
  const auto endless = stage.Start("endless.eff");
  stage.Run(0.1f);
  stage.world.End(endless);
  stage.Run(1);
  CHECK(stage.world.Exists(endless));
  stage.world.Remove(endless);
  stage.world.Remove(endless); // nothing happens
  CHECK(!stage.world.Exists(endless) && stage.world.Exists(handle) && stage.world.Count() == 3);
}

// A trail between a hand and another point of it is only as wide as the hand.
static void TestPointOfTrail() {
  Stage stage;
  stage.files[kTrailFile] = "*SWOOSH = \"claw\"\n{\n*VERTS = 2\n*SHAPE = 1\n*SWIPE_TYPE = 1\n*HOTPOINT_NAME = \"palm\"\n*SAMPLE_FPS = 64\n"
                            "*TIME_END_SEG = 1.0\n*SIZE_START = 1.0\n*SIZE_END = 1.0\n}\n";
  std::string claw = Write(Settings{.invisible = true});
  const std::string noTrail = "0.0, \"\" ";
  const auto at = claw.find(noTrail, claw.find("\"\" 0.0, 0.0"));
  CHECK(at != std::string::npos);
  claw.replace(at, noTrail.size(), "0.0, \"claw\" ");
  stage.Add("claw.parx", claw);
  std::string asked;
  Vector hand{};
  const auto effect = stage.Load("claw");
  CHECK(effect != ParticleLibrary::kNone);
  const auto handle = stage.world.Start(effect, kNoChange, true, [&](const std::string& name) -> std::optional<Vector> {
    asked = name;
    return hand + Vector{0, 0.25f, 0};
  });
  for (int i = 0; i < 20; ++i) {
    hand[0] += 0.1f;
    stage.world.Move(handle, At(hand[0], 0, 0));
    stage.Run(1.0f / 64);
  }
  CHECK(asked == "palm" && !stage.world.TrailQuads().empty());
  for (const auto& quad : stage.world.TrailQuads()) {
    for (const auto& corner : quad.quad.corners)
      CHECK((Near(corner.place[1], 0) || Near(corner.place[1], 0.25f)) && Near(corner.place[2], 0));
  }
}

static void TestOrder() {
  Stage stage;
  stage.Add("sorted.parx", Write(Settings{}));
  stage.Add("behind.parx", Write(Settings{.order = "DRAWORDER_BEHIND"}));
  stage.Add("near.parx", Write(Settings{.far = 25}));
  stage.Start("sorted", At(0, 0, 5));
  stage.Start("sorted", At(0, 0, -5));
  stage.Start("behind", At(0, 0, 8));
  stage.Start("near");
  stage.Run(0.1f);
  const auto& quads = stage.world.Quads();
  CHECK(quads.size() == 3 && Near(quads[0].distance, 2) && Near(quads[1].distance, 15) && Near(quads[2].distance, 5));
}

// Every shape gives places inside its size, with and without points.
static void TestShapes() {
  Chance chance;
  for (int shape = 0; shape <= static_cast<int>(ParticleEmitter::Shape::BoxEdge); ++shape) {
    for (const int points : {0, 1, 2, 7, 50}) {
      for (const bool aligned : {false, true}) {
        ParticleEmitter emitter;
        emitter.shape = static_cast<ParticleEmitter::Shape>(shape);
        emitter.points = points;
        emitter.alignToShape = aligned;
        emitter.shapeSize = {2, 3, 1, 4};
        float farthest = 0;
        for (std::uint32_t i = 0; i < 200; ++i) {
          const Matrix place = PlaceOnShape(emitter, i, chance);
          const Vector at = {place[0][3], place[1][3], place[2][3]};
          farthest = std::max(farthest, Length(at));
          for (std::size_t row = 0; row < 3; ++row)
            CHECK(Near(Length({place[row][0], place[row][1], place[row][2]}), 1));
        }
        CHECK(farthest <= 5.1f);
        emitter.shapeSize = {};
        const Matrix place = PlaceOnShape(emitter, 3, chance);
        CHECK(std::isfinite(place[0][3]) && std::isfinite(place[0][0]));
      }
    }
  }
}

// Chosen points of a whole ball turn once more: the only point of this ball is its lower end otherwise.
static void TestTurnedBall() {
  Chance chance;
  for (const auto shape : {ParticleEmitter::Shape::Ball, ParticleEmitter::Shape::BallEdge}) {
    for (const bool chosen : {false, true}) {
      ParticleEmitter emitter;
      emitter.shape = shape;
      emitter.points = 1;
      emitter.alignToShape = true;
      emitter.randomPoints = chosen;
      emitter.shapeSize = {2, 6.2831855f, 0, 0};
      bool turns = false;
      for (std::uint32_t i = 0; i < 20; ++i) {
        const Matrix place = PlaceOnShape(emitter, i, chance);
        CHECK(Near(Length({place[0][3], place[1][3], place[2][3]}), 2));
        turns = turns || std::abs(place[2][3]) > 0.5f;
      }
      CHECK(turns == chosen);
    }
  }
}

static void TestChance() {
  Chance chance;
  float sum = 0, low = 1, high = 0;
  std::array<int, 4> counts{};
  for (int i = 0; i < 4000; ++i) {
    const float value = chance.Unit();
    sum += value;
    low = std::min(low, value);
    high = std::max(high, value);
    ++counts[chance.Below(4)];
  }
  CHECK(low >= 0 && low < 0.01f && high < 1 && high > 0.99f && Near(sum / 4000, 0.5f, 0.02f));
  CHECK(*std::min_element(counts.begin(), counts.end()) > 850);
  CHECK(chance.Around(0) == 0 && chance.Below(0) == 0 && chance.Below(1) == 0);
}

static std::string LinkTo(const std::string& cause, const std::vector<std::string>& events) {
  std::string out = "*LINK = \n{\n*CAUSE = " + cause + "\n*EVENTS[ " + std::to_string(events.size()) + " ] = \n{\n";
  for (const std::string& event : events)
    out += "*EVENT = " + event + '\n';
  return out + "}\n}\n";
}
static std::string SpawnEvent(const std::string& name) { return "\"SpawnParticle\"\n{\n*Name = \"$\\Data\\Particle\\" + name + "\"\n}"; }

// A floor at the height 0, made of one material
struct Floor : ParticleWorld::Surroundings {
  std::uint32_t material = 1;
  std::vector<std::pair<EventKind, Vector>> events;
  std::vector<std::size_t> owners;

  std::optional<ParticleWorld::Contact> FindContact(const Vector& start, const Vector& way, float, std::size_t) override {
    if (start[1] < 0 || start[1] + way[1] >= 0)
      return std::nullopt;
    ParticleWorld::Contact contact;
    contact.fraction = start[1] / -way[1];
    contact.trigger.kinds = 2;
    contact.trigger.bits = material;
    return contact;
  }
  void Cause(const LinkEvent& event, ParticleWorld::Handle, const Vector& place, std::size_t owner) override {
    events.emplace_back(event.kind, place);
    owners.push_back(owner);
  }
};

// An effect can begin with the speed of its object.
static void TestPush() {
  Stage stage;
  stage.Add("spark.parx", Write(Settings{.lifetime = 5, .physics = true, .velocity = {0, 1, 0}}));
  const std::size_t effect = stage.Load("spark.par");
  const auto usual = stage.world.Start(effect, At(0, 0, 0)), pushed = stage.world.Start(effect, At(0, 0, 0));
  stage.world.Push(pushed, {3, 0, 0});
  for (int i = 0; i < 60; ++i)
    stage.world.Update(1 / 60.0f, {});
  const auto one = stage.world.PlaceOf(usual), other = stage.world.PlaceOf(pushed);
  CHECK(one && other && std::fabs((*one)[0]) < 0.01f && std::fabs((*other)[0] - 3) < 0.1f && std::fabs((*one)[1] - (*other)[1]) < 0.01f);
}

// A drop falls on the floor: it is gone, and there is a splash of the right kind.
static void TestLinks() {
  Stage stage;
  Floor floor;
  stage.world.SetSurroundings(&floor);
  const std::string remove = "\"Remove\"\n{\n}", sound = "\"Play sound\"\n{\n*A = 1\n}";
  stage.Add("splash.parx", Write(Settings{.lifetime = 1}));
  stage.Add("dust.parx", Write(Settings{.lifetime = 1}));
  stage.Add("drop.parx", Write(Settings{.lifetime = 5, .physics = true, .velocity = {0, -4, 0},
                                        .links = LinkTo("\"Collided\"\n{\n*MAny = 256\n}", {SpawnEvent("splash.par"), remove}) +
                                                 LinkTo("\"Collided\"\n{\n*Types = 2\n*MAny = 1\n}", {SpawnEvent("dust.par"), SpawnEvent("dust.par"), remove}) +
                                                 LinkTo("\"Setup\"", {sound}) + LinkTo("\"Died\"", {sound})}));
  const std::size_t effect = stage.Load("drop.par");
  CHECK(effect != ParticleLibrary::kNone);
  const auto drop = [&] {
    floor.events.clear();
    const auto handle = stage.world.Start(effect, At(1, 1, 0), false, {}, 7);
    CHECK(floor.events.size() == 1);
    stage.Run(0.2f);
    CHECK(stage.world.Exists(handle) && stage.world.Count() == 1);
    stage.Run(0.1f);
    CHECK(!stage.world.Exists(handle));
  };
  drop();
  CHECK(stage.world.Count() == 2 && floor.events.size() == 2 && floor.owners.back() == 7);
  CHECK(floor.events.back().first == EventKind::PlaySound && Near(floor.events.back().second[0], 1) && Near(floor.events.back().second[1], 0, 0.01f));
  CHECK(Near(stage.Middle()[1], 0, 0.01f));
  stage.Run(1.2f);
  CHECK(stage.world.Count() == 0);
  floor.material = 256;
  drop();
  CHECK(stage.world.Count() == 1);
  stage.Run(1.2f);
  floor.material = 8; // no link is for this: it falls on
  const auto handle = stage.world.Start(effect, At(0, 1, 0));
  stage.Run(1);
  CHECK(stage.world.Exists(handle) && stage.world.PlaceOf(handle).value()[1] < -2);
  stage.world.Remove(handle);
  CHECK(stage.world.Count() == 0);
  floor.material = 1;
  const auto quiet = stage.world.Start(effect, At(0, 1, 0));
  stage.world.IgnoreLinks(quiet);
  stage.Run(1);
  CHECK(stage.world.Exists(quiet) && stage.world.Count() == 1);
}

static void TestBounce() {
  Stage stage;
  Floor floor;
  stage.world.SetSurroundings(&floor);
  stage.Add("ball.parx", Write(Settings{.lifetime = 9, .physics = true, .velocity = {1, -4, 0},
                                        .links = LinkTo("\"Collided\"\n{\n*Types = 2\n}", {"\"ParticleB\"\n{\n*NormM = 0.5\n*TangM = 1.0\n}"})}));
  const auto ball = stage.Start("ball.par", At(0, 1, 0));
  stage.Run(1.25f); // down for 0.25 seconds, then up at half the speed
  const Vector place = stage.world.PlaceOf(ball).value_or(Vector{});
  CHECK(Near(place[0], 1.25f, 0.02f) && Near(place[1], 2, 0.05f));
}

// A particle whose place is calculated also feels the floor, once, and goes on unless its links end it.
static void TestTouch() {
  for (const bool ends : {false, true}) {
    Stage stage;
    Floor floor;
    stage.world.SetSurroundings(&floor);
    std::vector<std::string> events{"\"Play sound\"\n{\n*A = 1\n}"};
    if (ends)
      events.push_back("\"Remove\"\n{\n}");
    stage.Add("drop.parx", Write(Settings{.lifetime = 9, .gravity = 1, .links = LinkTo("\"Collided\"\n{\n*Types = 2\n}", events)}));
    const auto drop = stage.Start("drop.par", At(0, 1, 0));
    stage.Run(0.4f);
    CHECK(floor.events.empty() && stage.world.Exists(drop));
    stage.Run(0.6f);
    CHECK(floor.events.size() == 1 && std::fabs(floor.events[0].second[1]) < 0.02f);
    CHECK(stage.world.Exists(drop) == !ends);
  }
}

// Simple particles evaluate alpha once at spawn (CEmitSimple::Spawn).
static void TestSimpleAlphaOnce() {
  Stage stage;
  stage.Add("simple_alpha.parx", Write(Settings{.lifetime = 2, .alpha = "1 - t", .simple = true}));
  stage.Start("simple_alpha.par", At(0, 0, 0));
  stage.Run(0.01f);
  const auto first = stage.world.Quads();
  CHECK(first.size() == 1 && first[0].color[3] >= 250);
  stage.Run(0.8f); // t = 0.8 -> would drop to ~50 if re-evaluated per frame, stays ~255 for simple
  const auto later = stage.world.Quads();
  CHECK(later.size() == 1 && later[0].color[3] >= 250);
}

int main() {
  TestSimpleAlphaOnce();
  TestTouch();
  TestPush();
  TestLinks();
  TestBounce();
  TestChance();
  TestLibrary();
  TestRectangle();
  TestMovement();
  TestLifetime();
  TestPictures();
  TestEmitter();
  TestFollowing();
  TestSpeedOfFollowing();
  TestPointOfTrail();
  TestOrder();
  TestShapes();
  TestTurnedBall();
  return failures == 0 ? 0 : 1;
}
