// Tests of the animation reader and of the movement of the bones, with an animation made here.
#include "animation/pose.hpp"
#include "part_builder.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

struct BitWriter {
  Bytes bytes;
  int at = 0;
  void Add(int value, int count) {
    for (int i = 0; i < count; ++i, ++at) {
      if (at % 8 == 0)
        bytes.push_back(0);
      bytes.back() = static_cast<std::uint8_t>(bytes.back() | (value >> i & 1) << (at % 8));
    }
  }
  // The start, then the changes of the speed with 5 bits each
  void Curve(int start, std::initializer_list<int> changes) {
    Add(start, 16);
    Add(5, 4);
    for (const int change : changes)
      Add(change < 0 ? 16 | -change : change, 5);
    Add(16, 5);
  }
};

// Two bones and three frames, in blocks of two frames. One step of a turn is 1/10, of a move 1/2.
static Bytes Make(std::uint32_t format = 1, std::uint32_t frames = 3, int spareBytes = 0, bool endless = false) {
  BitWriter one;
  // First bone: w is left out and positive; no turn at first, then x = 0.6
  one.Add(3, 3);
  one.Add(3, 3);
  one.Curve(0, {0, 6});
  one.Curve(0, {0, 0});
  one.Add(0, 16); // the other way to store a curve: whole numbers
  one.Add(0, 4);
  one.Add(0, 16);
  one.Add(0, 16);
  // It moves up: 1, 2
  one.Curve(0, {0, 0});
  one.Curve(2, {0, 2});
  one.Curve(0, {0, 0});
  // Second bone: y is left out and negative; x, z, w = 0, 0, 0
  one.Add(5, 3);
  one.Add(5, 3);
  for (int i = 0; i < 3; ++i)
    endless ? one.Curve(0, {0, 0, 0}) : one.Curve(0, {0, 0});
  BitWriter two;
  two.Add(3, 3);
  two.Curve(6, {0});
  two.Curve(0, {0});
  two.Curve(0, {0});
  two.Curve(0, {0});
  two.Curve(-6 & 0xFFFF, {-2});
  two.Curve(0, {0});
  two.Add(5, 3);
  for (int i = 0; i < 3; ++i)
    two.Curve(0, {0});
  two.bytes.resize(two.bytes.size() + static_cast<std::size_t>(spareBytes));

  Builder b;
  const auto root = b.Add(0xFFFFFFFFu, "ANIM");
  b.Add(root, "HDR", Data(2u, 9.0f, frames, 10u, format));
  b.Add(root, "DOF", Bytes{6 | 2 << 3});
  Bytes stream{0, 2, 0, 2};
  Bytes more = Data(0.1f, 0.5f, static_cast<std::uint32_t>(one.bytes.size() + two.bytes.size()));
  for (const Bytes* part : {&more, &one.bytes, &two.bytes})
    stream.insert(stream.end(), part->begin(), part->end());
  b.Add(root, "STRM", stream);
  b.Add(root, "BKBY", Data(3u, 0u, static_cast<std::uint32_t>(one.bytes.size()),
                           static_cast<std::uint32_t>(one.bytes.size() + two.bytes.size())));
  return b.Finish();
}

static void TestReader() {
  std::string error;
  const Bytes good = Make();
  const auto animation = Animation::Parse(good, error);
  CHECK(animation.has_value());
  if (animation) {
    CHECK(animation->bones == 2 && animation->frames == 3 && animation->keys.size() == 6 && Near(animation->Length(), 0.2f));
    const auto& k = animation->keys;
    CHECK(Near(k[0].turn[0], 0) && Near(k[0].turn[3], 1) && Near(k[0].move[1], 1));
    CHECK(Near(k[2].turn[0], 0.6f) && Near(k[2].turn[3], 0.8f) && Near(k[2].move[1], 2));
    CHECK(Near(k[4].turn[0], 0.6f) && Near(k[4].move[1], -4));
    CHECK(Near(k[1].turn[1], -1) && Near(k[1].turn[3], 0) && k[1].move[1] == 0);
  }
  CHECK(Animation::IsAnimation(good) && !Animation::IsAnimation({}));
  CHECK(!Animation::Parse({}, error));
  CHECK(!Animation::Parse(Make(0), error));
  CHECK(!Animation::Parse(Make(1, 5), error));
  CHECK(!Animation::Parse(Make(1, 4), error));
  CHECK(!Animation::Parse(Make(1, 0), error));
  CHECK(!Animation::Parse(Make(1, 0xFFFFFFFFu), error));
  CHECK(!Animation::Parse(Make(1, 3, 1), error));        // more data than the animation needs
  CHECK(!Animation::Parse(Make(1, 3, 0, true), error)); // a curve with more frames than the block
  for (std::size_t size = 0; size < good.size(); ++size)
    CHECK(!Animation::Parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
}

static void TestPose() {
  // A first bone at (1, 2, 3), and a second one 5 higher. At rest, neither is turned.
  Character character;
  character.bones.resize(2);
  character.bones[0].restMove = {-1, -2, -3};
  character.bones[0].restTurn = {0, 0, 0, 1};
  character.bones[1].parent = 0;
  character.bones[1].offset = {0, 5, 0};
  character.bones[1].restMove = {-1, -7, -3};
  character.bones[1].restTurn = {0, 0, 0, 1};
  Character::Vertex vertex{};
  vertex.position = {1, 9, 3}; // 2 above the second bone
  vertex.normal = {0, 1, 0};
  vertex.bones = {1, 0, 0};
  vertex.weights = {1, 0, 0};
  vertex.normalBone = 1;
  character.vertices = {vertex, vertex};
  character.vertices[1].weights = {0.5f, 0.5f, 0};
  character.vertices[1].normalBone = 0;

  // The second bone turns a quarter around z, from up to the left.
  Animation animation;
  animation.bones = 2;
  animation.frames = 3;
  animation.framesPerSecond = 1;
  animation.keys.resize(6);
  const float half = std::sqrt(0.5f);
  for (std::size_t frame = 0; frame < 3; ++frame)
    animation.keys[frame * 2].move = {1 + 100 * static_cast<float>(frame), 2, 3}; // walks away, which is up to the game
  animation.keys[3].turn = animation.keys[5].turn = {0, 0, -half, -half}; // the same as {0, 0, half, half}

  std::vector<Character::Vertex> out;
  MoveVertices(character, PoseBones(character, animation, 0), out);
  CHECK(Near(out[0].position[0], 1) && Near(out[0].position[1], 9) && Near(out[0].position[2], 3)); // at rest
  MoveVertices(character, PoseBones(character, animation, 1), out);
  CHECK(Near(out[0].position[0], -1) && Near(out[0].position[1], 7) && Near(out[0].normal[0], -1));
  CHECK(Near(out[1].position[0], 0) && Near(out[1].position[1], 8) && Near(out[1].normal[1], 1)); // half of each bone
  MoveVertices(character, PoseBones(character, animation, 0.5f), out);
  CHECK(Near(out[0].position[0], 1 - 2 * half) && Near(out[0].position[1], 7 + 2 * half)); // an eighth, the short way
  MoveVertices(character, PoseBones(character, animation, 2), out);
  CHECK(Near(out[0].position[1], 9)); // starts again
  std::array<float, 3> low{}, high{};
  FindBox(character, animation, low, high);
  CHECK(Near(low[0], -1) && Near(high[0], 1) && Near(low[1], 7) && Near(high[1], 9) && Near(low[2], 3) && Near(high[2], 3));
}

// An arm as long as that of Vexx. However near the hold is, the glove starts by the shoulder and points to it.
static void TestHold() {
  Character character;
  for (int i = 0; i < 6; ++i) {
    Character::Bone bone;
    bone.parent = i - 1;
    if (i > 0)
      bone.offset = {-0.11f, 0, 0}; // the right arm goes along -x
    bone.restTurn = {0, 0, 0, 1};
    character.bones.push_back(bone);
  }
  const std::vector<Animation::Key> still(6);
  const auto rest = PoseBones(character, still);
  const Arm arm{0, 1, 2, 3, 5, 1};
  const auto distance = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
  };
  for (const std::array<float, 3> hold : {std::array<float, 3>{0.05f, 0.25f, -0.1f}, {0.1f, 0.5f, -0.1f}, {0, 0.6f, 0}, {0.3f, 0.1f, -0.4f}}) {
    auto bones = rest;
    HoldOn(character, bones, arm, hold, {0, 0, 1}, 0);
    CHECK(bones == rest);
    HoldOn(character, bones, arm, hold, {0, 0, 1}, 1);
    const auto shoulder = JointOf(character, bones, 0), glove = JointOf(character, bones, 2);
    const auto wrist = JointOf(character, bones, 3), hand = JointOf(character, bones, 5);
    CHECK(Near(distance(shoulder, {0, 0, 0}), 0));
    CHECK(distance(glove, shoulder) < 0.25f);
    // Glove, wrist and hand are on the line to the hold.
    const float whole = distance(glove, hold);
    CHECK(Near(distance(glove, wrist), 0.4f * whole) && Near(distance(wrist, hold), 0.6f * whole));
    CHECK(Near(distance(wrist, hand), 0.22f) && distance(hand, hold) < 0.2f);
    // The bones keep their size, and the back of the hand (here -z of the bone) looks to the back.
    for (const auto& bone : bones)
      for (int i = 0; i < 3; ++i)
        CHECK(Near(std::hypot(bone[0][i], bone[1][i], bone[2][i]), 1));
    CHECK(bones[3][2][2] < -0.3f && Near(distance({bones[3][0][2], bones[3][1][2], bones[3][2][2]}, {bones[5][0][2], bones[5][1][2], bones[5][2][2]}), 0));
  }
}

// The signs that the four kinds of heads in the game need
static void TestHeads() {
  Character character;
  for (int i = 0; i < 2; ++i) {
    Character::Bone bone;
    bone.parent = i - 1;
    bone.restTurn = {0, 0, 0, 1};
    character.bones.push_back(bone);
  }
  const float c = std::cos(0.5f), s = std::sin(0.5f);
  CHECK(Near(BendAtRest(character, 1, 0.5f)[0][2], s) && Near(BendAtRest(character, 1, 0.5f)[2][0], -s));
  const Matrix still = TurnAtRest(character, 1, 0, 0, 0);
  CHECK(still == kNoChange);
  const Matrix aroundX = TurnAtRest(character, 1, 0, 0.5f, 0), aroundZ = TurnAtRest(character, 1, 0, 0.5f, 2);
  CHECK(Near(aroundX[1][2], s) && Near(aroundX[2][1], -s) && Near(aroundX[0][0], 1));
  CHECK(Near(aroundZ[0][1], s) && Near(aroundZ[1][0], -s) && Near(aroundZ[2][2], 1));
  // Which turn is around the axis of the parent
  const Matrix usual = TurnAtRest(character, 1, 0.5f, 0.5f, 2), swapped = TurnAtRest(character, 1, 0.5f, 0.5f, 2, true);
  CHECK(Near(usual[2][2], c) && Near(usual[2][1], -s * s) && Near(usual[1][2], 0));
  CHECK(Near(swapped[2][2], c) && Near(swapped[2][1], 0) && Near(swapped[1][2], -s * s));
}

static void TestAnimationPlayer() {
  // GetTranslationMasks & EvaluateBlend
  const auto m = GetTranslationMasks(1 | 16 | 32);
  CHECK(Near(m.keep[0], 0) && Near(m.keep[1], 1) && Near(m.keep[2], 1));
  CHECK(Near(m.remove[0], 0) && Near(m.remove[1], 1) && Near(m.remove[2], 1));
  CHECK(Near(EvaluateBlend(BlendCurve::Linear, 0.5f), 0.5f));
  CHECK(EvaluateBlend(BlendCurve::Accel, 0.5f) < 0.5f && EvaluateBlend(BlendCurve::Decel, 0.5f) > 0.5f);
  CHECK(Near(EvaluateBlend(BlendCurve::SlowInOut, 0.5f), 0.5f) && EvaluateBlend(BlendCurve::SlowInOut, 0.25f) < 0.25f);

  // Two simple 1-bone animations
  Animation a, b;
  a.bones = b.bones = 1;
  a.frames = b.frames = 3;
  a.framesPerSecond = b.framesPerSecond = 1; // length = 2s
  a.keys.resize(3);
  b.keys.resize(3);
  for (std::size_t i = 0; i < 3; ++i) {
    a.keys[i].move = {static_cast<float>(i) * 2, static_cast<float>(i), 0};
    b.keys[i].move = {0, 0, static_cast<float>(i) * 4};
  }
  // TakePose honors y carry (bit 2) and keep bits 16/32/64
  const auto carriedY = TakePose(a, 1.0f, 1 | 2);
  CHECK(Near(carriedY[0].move[0], 0) && Near(carriedY[0].move[1], 0));
  const auto suppressedX = TakePose(a, 1.0f, 16);
  CHECK(Near(suppressedX[0].move[0], 0) && Near(suppressedX[0].move[1], 1));

  // Playlist: a plays once, then switches to b; root motion extracted along x (mask bit 8)
  AnimationPlayer player;
  player.SetAnimation({{&a, 0, 1, 8, BlendCurve::None, 0, false, false}, {&b, 0, 1, 0, BlendCurve::SlowInOut, 0.5f, false, false}});
  CHECK(player.Current() == &a);
  player.Update(1.0f);
  CHECK(player.Current() == &a && Near(player.RootMovement()[0], 2.0f));
  player.Update(1.5f);
  CHECK(player.ReachedEnd());
  player.Update(0.25f);
  CHECK(player.Current() == &b);

  // Ping-pong mode (4): reverses direction at end
  AnimationPlayer ping;
  ping.SetAnimation({&a, 4, 1, 0, BlendCurve::None, 0, false, false});
  ping.Update(1.5f);
  CHECK(Near(ping.Time(), 1.5f));
  ping.Update(1.0f); // hits 2.0 and bounces back to 1.5
  CHECK(Near(ping.Time(), 1.5f));

  // KeepPhase (flag bit 2)
  AnimationPlayer phased;
  phased.SetAnimation({&a, 0, 1, 0, BlendCurve::None, 0, false, false});
  phased.Update(1.0f); // phase 0.5
  phased.SetAnimation({&b, 0, 1, 0, BlendCurve::Linear, 0.2f, false, true});
  phased.Update(0.0f);
  CHECK(phased.Current() == &b && Near(phased.Time(), 1.0f));
}

int main() {
  TestAnimationPlayer();
  TestHold();
  TestHeads();
  TestReader();
  TestPose();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
