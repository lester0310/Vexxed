#include "pose.hpp"

#include "face.hpp"
#include "files/vector.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vexxed {
namespace {

using Vector = std::array<float, 3>;
using Turn = std::array<float, 4>;

Matrix MakeMatrix(const Turn& q, const Vector& move) {
  const auto [x, y, z, w] = q;
  return {{{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), move[0]},
           {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), move[1]},
           {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y), move[2]}}};
}

Animation::Key Blend(const Animation::Key& a, const Animation::Key& b, float amount) {
  float dot = 0;
  for (std::size_t i = 0; i < 4; ++i)
    dot += a.turn[i] * b.turn[i];
  const float sign = dot < 0 ? -1.0f : 1.0f; // a turn and its opposite numbers mean the same: take the short way
  Animation::Key out;
  float square = 0;
  for (std::size_t i = 0; i < 4; ++i) {
    out.turn[i] = a.turn[i] + amount * (sign * b.turn[i] - a.turn[i]);
    square += out.turn[i] * out.turn[i];
  }
  const float scale = square > 0 ? 1 / std::sqrt(square) : 0;
  for (float& value : out.turn)
    value *= scale;
  for (std::size_t i = 0; i < 3; ++i)
    out.move[i] = a.move[i] + amount * (b.move[i] - a.move[i]);
  return out;
}

} // namespace

float TimeIn(const Animation& animation, float seconds) {
  const float length = animation.Length();
  return length > 0 ? std::fmod(std::max(seconds, 0.0f), length) : 0;
}

std::vector<Animation::Key> TakePose(const Animation& animation, float seconds) {
  const float position = TimeIn(animation, seconds) * static_cast<float>(animation.framesPerSecond);
  const std::size_t first = std::min(static_cast<std::size_t>(position), animation.frames - 1);
  const std::size_t second = std::min(first + 1, animation.frames - 1);
  std::vector<Animation::Key> pose(animation.bones);
  for (std::size_t i = 0; i < pose.size(); ++i)
    pose[i] = Blend(animation.keys[first * animation.bones + i], animation.keys[second * animation.bones + i],
                    position - static_cast<float>(first));
  if (!pose.empty()) {
    // The height above the ground changes, the place on it stays that of the first frame.
    const Vector& start = animation.keys[0].move;
    pose[0].move = {start[0], pose[0].move[1], start[2]};
  }
  return pose;
}

std::vector<Animation::Key> BlendPoses(const std::vector<Animation::Key>& a, const std::vector<Animation::Key>& b, float amount) {
  std::vector<Animation::Key> pose(std::min(a.size(), b.size()));
  for (std::size_t i = 0; i < pose.size(); ++i)
    pose[i] = Blend(a[i], b[i], amount);
  return pose;
}

std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& keys) {
  std::vector<Matrix> pose(character.bones.size());
  for (std::size_t i = 0; i < pose.size(); ++i) {
    const auto& bone = character.bones[i];
    const auto& key = keys[i];
    if (bone.parent < 0) {
      pose[i] = MakeMatrix(key.turn, key.move);
    } else {
      const Vector move = {bone.offset[0] + key.move[0], bone.offset[1] + key.move[1], bone.offset[2] + key.move[2]};
      pose[i] = Multiply(pose[static_cast<std::size_t>(bone.parent)], MakeMatrix(key.turn, move));
    }
  }
  for (std::size_t i = 0; i < pose.size(); ++i) {
    const Matrix turn = MakeMatrix(character.bones[i].restTurn, {});
    pose[i] = Multiply(pose[i], MakeMatrix(character.bones[i].restTurn, Rotate(turn, character.bones[i].restMove)));
  }
  return pose;
}

std::vector<Matrix> PoseBones(const Character& character, const Animation& animation, float seconds) {
  return PoseBones(character, TakePose(animation, seconds));
}

Vector JointOf(const Character& character, const std::vector<Matrix>& bones, std::size_t bone) {
  const Vector& move = character.bones[bone].restMove;
  return Transform(bones[bone], {-move[0], -move[1], -move[2]});
}

namespace {

// Turns everything around `from`, so that what was in the direction `before` is in the direction `after`, and then moves
// `from` to `to`. Both directions have the length 1.
Matrix TurnAndMove(const Vector& before, const Vector& after, const Vector& from, const Vector& to) {
  using namespace vector_math;
  const Vector axis = Cross(before, after);
  const float w = 1 + Dot(before, after);
  const float length = std::sqrt(Dot(axis, axis) + w * w);
  const Turn turn = length > 0.001f ? Turn{axis[0] / length, axis[1] / length, axis[2] / length, w / length} : Turn{0, 0, 0, 1};
  Matrix result = MakeMatrix(turn, {});
  const Vector turned = Rotate(result, from);
  for (std::size_t i = 0; i < 3; ++i)
    result[i][3] = to[i] - turned[i];
  return result;
}

} // namespace

void Reach(const Character& character, std::vector<Matrix>& bones, const Arm& arm, Vector target, float amount) {
  using namespace vector_math;
  const Vector shoulder = JointOf(character, bones, arm.shoulder), elbow = JointOf(character, bones, arm.elbow);
  const Vector hand = JointOf(character, bones, arm.hand);
  const float upper = Length(elbow - shoulder), lower = Length(hand - elbow);
  target = hand + (target - hand) * amount;
  const Vector way = Direction(target - shoulder, {0, 1, 0});
  const float nearest = std::fabs(upper - lower) + 0.001f, farthest = std::max(upper + lower - 0.001f, nearest);
  const float distance = std::clamp(Length(target - shoulder), nearest, farthest);
  // The elbow stays on the side on which it is.
  const float along = (distance * distance + upper * upper - lower * lower) / (2 * distance);
  const Vector bend = elbow - shoulder;
  const Vector side = Direction(bend - way * Dot(bend, way), Direction(Cross(way, {0, 0, 1}), {1, 0, 0}));
  const Vector newElbow = shoulder + way * along + side * std::sqrt(std::max(upper * upper - along * along, 0.0f));
  const Vector newHand = shoulder + way * distance;
  const Matrix turnUpper = TurnAndMove(Direction(bend, way), Direction(newElbow - shoulder, way), shoulder, shoulder);
  const Matrix turnLower = TurnAndMove(Direction(hand - elbow, way), Direction(newHand - newElbow, way), elbow, newElbow);
  enum : char { kNone, kUpper, kLower };
  std::vector<char> parts(bones.size(), kNone);
  for (std::size_t i = arm.shoulder; i < bones.size(); ++i) { // a parent always comes first
    const int parent = character.bones[i].parent;
    parts[i] = i == arm.shoulder ? kUpper : i == arm.elbow ? kLower : parent >= 0 ? parts[static_cast<std::size_t>(parent)] : char{kNone};
    if (parts[i] != kNone)
      bones[i] = Multiply(parts[i] == kUpper ? turnUpper : turnLower, bones[i]);
  }
}

void FindBox(const Character& character, const Animation& animation, std::array<float, 3>& low, std::array<float, 3>& high) {
  std::vector<Character::Vertex> vertices;
  bool first = true;
  for (std::size_t frame = 0; frame < animation.frames; ++frame) {
    const float seconds = static_cast<float>(frame) / static_cast<float>(animation.framesPerSecond);
    MoveVertices(character, PoseBones(character, animation, seconds), vertices);
    for (const Character::Vertex& vertex : vertices) {
      if (first)
        low = high = vertex.position;
      first = false;
      for (std::size_t i = 0; i < 3; ++i) {
        low[i] = std::min(low[i], vertex.position[i]);
        high[i] = std::max(high[i], vertex.position[i]);
      }
    }
  }
}

void MoveVertices(const Character& character, const std::vector<Matrix>& bones, std::vector<Character::Vertex>& out,
                  const Face* face) {
  out = character.vertices;
  if (face)
    face->Move(out);
  for (Character::Vertex& vertex : out) {
    Vector position{};
    for (std::size_t i = 0; i < 3; ++i) {
      if (vertex.weights[i] == 0)
        continue;
      const Vector moved = Transform(bones[vertex.bones[i]], vertex.position);
      for (std::size_t axis = 0; axis < 3; ++axis)
        position[axis] += vertex.weights[i] * moved[axis];
    }
    vertex.position = position;
    vertex.normal = Rotate(bones[vertex.normalBone], vertex.normal);
  }
}

} // namespace vexxed
