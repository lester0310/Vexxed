// Tests of the facial expressions: which ones belong to an animation, how strong they are, and how they move the vertices.
#include "animation/face.hpp"
#include "animation/pose.hpp"
#include "player/vexx_animator.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static TextPart Text(const char* name, const char* text, std::vector<TextPart> parts = {}) { return {name, text, {}, std::move(parts)}; }
static TextPart Number(const char* name, double number) { return {name, "", {number}, {}}; }

static TextPart Show(const char* name, double strength, std::vector<TextPart> more = {}) {
  TextPart event = Text("event", "MorphExpr", {Text("n", name), Number("m", strength), Number("a", 3), Number("s", 6), Number("r", 9)});
  event.parts.insert(event.parts.end(), more.begin(), more.end());
  return event;
}

static TextPart MakeActor() {
  const TextPart start = Text("event", "Name.", {Text("name", "blink"), Number("ed", 0)});
  const TextPart again = Text("event", "Name.", {Text("name", "Blink"), Number("ed", 7), Number("ex", 6)});
  return Text("actor", "", {
      Text("mmds", "", {Text("mrph", "Blink", {Text("file", "$/\\Data\\Blink.msf")}), Text("mrph", "sad", {Text("file", "$/\\Data\\Sad.msf")})}),
      Text("link_lists", "", {
          Text("links", "$/\\Data\\Walk.anm", {Text("link", "", {Text("cause", "Time", {Number("time", 0)}), Text("events", "", {Show("sad", 1)})})}),
          Text("links", "$/\\Data\\Run.anm", {Text("link", "", {
              Text("cause", "Time", {Number("time", 0.5)}),
              Text("events", "", {Text("event", "Play sound"), Show("SAD", 0.4), Show("unknown", 1), Show("blink", 1, {Number("targetid", 5)})})}),
              Text("link", "", {Text("cause", "Touch"), Text("events", "", {Show("sad", 1)})})}),
      }),
      Text("links", "", {
          Text("link", "", {Text("cause", "Setup"), Text("events", "", {start})}),
          Text("link", "", {Text("cause", "Name", {Text("name", "blink")}),
                            Text("events", "", {Show("blink", 1, {Number("ed", 3), Number("ex", 2)}), again})}),
      }),
  });
}

static void TestNames() {
  TextPart actor = MakeActor();
  const auto names = ExpressionNames::Read(actor, Text("anim", "", {Text("anim_file", "Y:\\Data\\run.anm"), Text("morph_file", "Y:\\Data\\Run.msf")}));
  CHECK(names.file == "data\\run.msf" && names.cues.size() == 1);
  if (names.cues.size() == 1) {
    const auto& cue = names.cues[0];
    CHECK(cue.file == "data\\sad.msf" && cue.time == 0.5f && Near(cue.strength, 0.4f) && cue.fadeIn == 3 && cue.hold == 6 && cue.fadeOut == 9);
  }
  CHECK(ExpressionNames::Read(actor, Text("anim", "", {Text("anim_file", "Y:\\Data\\other.anm"), Text("morph_file", "")})).IsEmpty());
  CHECK(ExpressionNames::Read(Text("actor", ""), Text("anim", "")).IsEmpty());

  const auto files = ExpressionNames::Files(actor);
  CHECK(files.size() == 2 && files.contains("sad") && files.at("blink") == "data\\blink.msf");
  CHECK(ExpressionNames::Files(Text("actor", "")).empty());

  const auto blink = BlinkNames::Read(actor);
  CHECK(blink && blink->cue.file == "data\\blink.msf" && blink->delay == 3 && blink->delayRange == 2 && blink->again == 7 && blink->againRange == 6);
  actor.parts[2].parts.erase(actor.parts[2].parts.begin()); // nothing starts it
  CHECK(!BlinkNames::Read(actor) && !BlinkNames::Read(Text("actor", "")));
}

// Two targets for a model with three vertices
static ExpressionTargets MakeTargets() { return {{{{0, {1, 0, 0}}, {1, {0, 2, 0}}}, {{1, {0, 0, 4}}}}}; }

static Expression MakeExpression(std::vector<float> strengths) {
  Expression expression;
  expression.targets = {0, 1};
  expression.modelTargets = 2;
  expression.frames = strengths.size() / 2;
  expression.framesPerSecond = 10;
  expression.strengths = std::move(strengths);
  return expression;
}

static void TestOwnExpression() {
  Face face(MakeTargets());
  FaceClip clip;
  clip.expression = MakeExpression({0, 1.4f, 1, 0.04f, 0.5f, -1});
  const auto& now = face.Strengths();
  face.Update(clip, 0, 0, 0.2f, 0);
  CHECK(now.size() == 2 && now[0] == 0 && now[1] == 1); // never more than 1
  face.Update(clip, 0, 0.05f, 0.2f, 0.05f);
  CHECK(Near(now[0], 0.5f) && Near(now[1], 0.72f)); // half way between 1.4 and 0.04
  face.Update(clip, 0.05f, 0.1f, 0.2f, 0.05f);
  CHECK(Near(now[0], 1) && now[1] == 0); // too weak
  face.Update(clip, 0.1f, 5, 9, 0.1f); // the animation is longer
  CHECK(Near(now[0], 0.5f) && now[1] == 0);
  // Another animation without an expression: at once the face at rest
  face.Update({}, 0, 0.1f, 1, 0.1f);
  CHECK(now[0] == 0 && now[1] == 0);
  clip.expression = MakeExpression({0.3f, 0});
  face.Update(clip, 0, 1, 2, 0.1f); // only one picture
  CHECK(Near(now[0], 0.3f));
}

static void TestCues() {
  Face face(MakeTargets());
  FaceClip clip;
  clip.cues.push_back({{1}, 0.5f, 0.8f, 0.2f, 0.4f, 0.2f});
  const float& now = face.Strengths()[1];
  face.Update(clip, 0.3f, 0.5f, 1, 0.2f); // begins only after this moment
  CHECK(now == 0);
  face.Update(clip, 0.5f, 0.6f, 1, 0.1f);
  CHECK(Near(now, 0.4f)); // half of the way
  face.Update(clip, 0.6f, 0.8f, 1, 0.2f);
  CHECK(Near(now, 0.8f));
  // It goes on when the animation changes.
  face.Update({}, 0, 0.4f, 1, 0.4f);
  CHECK(Near(now, 0.4f));
  face.Update({}, 0.4f, 0.6f, 1, 0.2f);
  CHECK(now == 0);
  // When the animation starts again, the moment can be before the end or after the start.
  face.Update(clip, 0.4f, 0.1f, 1, 0.7f);
  CHECK(Near(now, 0.8f));
  Face other(MakeTargets());
  clip.cues[0].time = 0;
  other.Update(clip, 0.9f, 0.1f, 1, 0.2f);
  CHECK(Near(other.Strengths()[1], 0.4f));
  // Stopped at the moment of the cue
  Face third(MakeTargets());
  third.Update(clip, 0, 0, 1, 0.1f);
  third.Update(clip, 0, 0, 1, 0.1f);
  CHECK(third.Strengths()[1] == 0);

  // Several add up to 1 at most, and there are never more than 6.
  Face many(MakeTargets());
  clip.cues.assign(10, {{0}, 0, 0.1f, 0, 1, 0});
  many.Update(clip, 0, 0.1f, 1, 0.1f);
  CHECK(Near(many.Strengths()[0], 0.6f));
  Face strong(MakeTargets());
  clip.cues.assign(3, {{0}, 0, 0.7f, 0, 1, 0});
  strong.Update(clip, 0, 0.1f, 1, 0.1f);
  CHECK(strong.Strengths()[0] == 1);
}

static void TestBlink() {
  Face face(MakeTargets());
  BlinkNames names;
  names.delay = 3, names.delayRange = 2, names.again = 7, names.againRange = 6;
  face.SetBlink({{0}, 0, 1, 0.1f, 0.1f, 0.1f}, names);
  int blinks = 0, frames = 0;
  float before = 0;
  for (int i = 0; i < 60 * 700; ++i) {
    face.Update({}, 0, 0, 1, 1 / 60.0f);
    const float now = face.Strengths()[0];
    CHECK(i > 58 || now == 0); // the first one comes after 1 to 5 seconds
    blinks += now > 0 && before == 0 ? 1 : 0;
    frames += now > 0 ? 1 : 0;
    before = now;
  }
  CHECK(blinks > 70 && blinks < 130); // about every 7 seconds
  CHECK(frames < blinks * 40);
}

static void TestLoad() {
  std::vector<std::string> warnings;
  const auto read = [](const std::string&, std::string& error) -> std::optional<std::vector<std::uint8_t>> {
    error = "missing";
    return std::nullopt;
  };
  ExpressionNames names;
  names.file = "a.msf";
  names.cues.push_back({"b.msf", 0, 1, 0, 0, 0});
  const auto clip = FaceClip::Load(names, MakeTargets(), read, [&](const std::string& message) { warnings.push_back(message); });
  CHECK(clip.IsEmpty() && warnings.size() == 2 && warnings[0] == "a.msf: missing");
}

// The expression moves the vertices before the bones do. The normals stay.
static void TestVertices() {
  Character character;
  character.bones.resize(1);
  character.bones[0].restTurn = {0, 0, 0, 1};
  Character::Vertex vertex{{1, 1, 1}, {0, 1, 0}};
  vertex.weights = {1, 0, 0};
  character.vertices.assign(3, vertex);
  const std::vector<Matrix> bones = {{{{0, -1, 0, 10}, {1, 0, 0, 0}, {0, 0, 1, 0}}}}; // a quarter turn, then a move
  std::vector<Character::Vertex> rest, moved;
  MoveVertices(character, bones, rest);
  Face face(MakeTargets());
  FaceClip clip;
  clip.expression = MakeExpression({0.5f, 1});
  face.Update(clip, 0, 0, 0, 0);
  MoveVertices(character, bones, moved, &face);
  CHECK(moved.size() == 3);
  CHECK(Near(moved[0].position[1] - rest[0].position[1], 0.5f) && Near(moved[0].position[0], rest[0].position[0])); // x became y
  CHECK(Near(moved[1].position[0] - rest[1].position[0], -1) && Near(moved[1].position[2] - rest[1].position[2], 4));
  CHECK(moved[2].position == rest[2].position);
  for (std::size_t i = 0; i < moved.size(); ++i)
    CHECK(moved[i].normal == rest[i].normal);
}

// Another model with as many targets goes on with the same expressions; one with fewer is refused.
static void TestChangeTargets() {
  Character character;
  character.bones.resize(1);
  character.vertices.resize(3);
  Face face(MakeTargets());
  FaceClip clip;
  clip.expression = MakeExpression({0.5f, 1});
  face.Update(clip, 0, 0, 0, 0);
  const auto strengths = face.Strengths();
  ExpressionTargets fewer = MakeTargets(), other = MakeTargets();
  fewer.targets.pop_back();
  CHECK(!face.ChangeTargets(fewer) && face.Targets().targets.size() == strengths.size());
  for (auto& target : other.targets)
    target = {{2, {0, 1, 0}}}; // all of them move only the last vertex
  CHECK(face.ChangeTargets(other) && face.Strengths() == strengths);
  float sum = 0;
  for (const float strength : strengths)
    sum += strength;
  face.Move(character.vertices);
  CHECK(sum > 0 && Near(character.vertices[2].position[1], sum) && character.vertices[0].position == Vector{});
}

// Vexx's face follows the animation that he shows most.
static void TestAnimator() {
  VexxAnimator::Animations animations;
  for (Animation& animation : animations) {
    animation.bones = 1;
    animation.frames = 11;
    animation.framesPerSecond = 10;
    animation.keys.resize(11);
  }
  const VexxSettings settings;
  VexxAnimator animator;
  Vexx vexx;
  vexx.action = Vexx::Action::Idle;
  const auto& shown = animator.GetShown();
  animator.Update(animations, settings, vexx, 0.4f);
  CHECK(shown.clip == Clip::Idle && shown.before == 0 && Near(shown.now, 0.4f));
  animator.Update(animations, settings, vexx, 0.8f); // starts again
  CHECK(Near(shown.before, 0.4f) && Near(shown.now, 0.2f));
  vexx.action = Vexx::Action::Move;
  vexx.averageSpeed = 1; // more sneaking than walking
  animator.Update(animations, settings, vexx, 0.3f);
  CHECK(shown.clip == Clip::Sneak && shown.before == 0 && Near(shown.now, 0.3f));
}

// Morph::CMorphTable::Add keeps at most the last 4 active morph targets per vertex.
static void TestMorphLimitPerVertex() {
  ExpressionTargets targets;
  targets.targets.resize(6);
  for (std::size_t i = 0; i < 6; ++i)
    targets.targets[i] = {{0, {static_cast<float>(i + 1), 0, 0}}};
  Expression expr;
  expr.targets = {0, 1, 2, 3, 4, 5};
  expr.modelTargets = 6;
  expr.frames = 1;
  expr.framesPerSecond = 10;
  expr.strengths = {1, 1, 1, 1, 1, 1};
  Face face(targets);
  FaceClip clip;
  clip.expression = expr;
  face.Update(clip, 0, 0, 0, 0);
  std::vector<Character::Vertex> vertices(1);
  face.Move(vertices);
  // Last 4 targets (indices 2, 3, 4, 5 -> moves 3 + 4 + 5 + 6 = 18), not all 6 (21).
  CHECK(Near(vertices[0].position[0], 18.0f));
}

int main() {
  TestMorphLimitPerVertex();
  TestAnimator();
  TestNames();
  TestOwnExpression();
  TestCues();
  TestBlink();
  TestLoad();
  TestVertices();
  TestChangeTargets();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
