#include "pose.hpp"

#include "collision/solid_world.hpp"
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

// The turn from the bone to the model at rest
Matrix RestOf(const Character::Bone& bone) {
  const Matrix turn = MakeMatrix(bone.restTurn, {});
  return MakeMatrix(bone.restTurn, Rotate(turn, bone.restMove));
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

std::vector<Animation::Key> TakePose(const Animation& animation, float seconds, std::uint32_t carried) {
  const float position = TimeIn(animation, seconds) * static_cast<float>(animation.framesPerSecond);
  const std::size_t first = std::min(static_cast<std::size_t>(position), animation.frames - 1);
  const std::size_t second = std::min(first + 1, animation.frames - 1);
  std::vector<Animation::Key> pose(animation.bones);
  for (std::size_t i = 0; i < pose.size(); ++i)
    pose[i] = Blend(animation.keys[first * animation.bones + i], animation.keys[second * animation.bones + i],
                    position - static_cast<float>(first));
  if (!pose.empty()) {
    // The height above the ground always changes. Where the object would be carried, its place stays that of the first frame.
    const Vector& start = animation.keys[0].move;
    if ((carried & 1) != 0)
      pose[0].move[0] = start[0];
    if ((carried & 4) != 0)
      pose[0].move[2] = start[2];
  }
  return pose;
}

std::vector<Animation::Key> BlendPoses(const std::vector<Animation::Key>& a, const std::vector<Animation::Key>& b, float amount) {
  std::vector<Animation::Key> pose(std::min(a.size(), b.size()));
  for (std::size_t i = 0; i < pose.size(); ++i)
    pose[i] = Blend(a[i], b[i], amount);
  return pose;
}

Matrix RestTurn(const Character::Bone& bone) { return MakeMatrix(bone.restTurn, {}); }

std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& keys) {
  return PoseBones(character, keys, nullptr);
}

std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& keys, const BoneChange& change) {
  std::vector<Matrix> pose(character.bones.size());
  for (std::size_t i = 0; i < pose.size(); ++i) {
    const auto& bone = character.bones[i];
    const auto& key = keys[i];
    const bool isFirst = bone.parent < 0;
    const Matrix& parent = isFirst ? kNoChange : pose[static_cast<std::size_t>(bone.parent)];
    const Vector move = {bone.offset[0] + key.move[0], bone.offset[1] + key.move[1], bone.offset[2] + key.move[2]};
    Matrix own = MakeMatrix(key.turn, isFirst ? key.move : move);
    if (change)
      change(i, parent, own);
    pose[i] = isFirst ? own : Multiply(parent, own);
  }
  for (std::size_t i = 0; i < pose.size(); ++i) {
    pose[i] = Multiply(pose[i], RestOf(character.bones[i]));
  }
  return pose;
}

namespace {

// Around the axis x, y or z
Matrix Around(std::size_t axis, float angle) {
  const std::size_t second = (axis + 1) % 3, third = (axis + 2) % 3;
  Matrix turn = kNoChange;
  turn[second][second] = turn[third][third] = std::cos(angle);
  turn[third][second] = std::sin(angle);
  turn[second][third] = -std::sin(angle);
  return turn;
}

// How the bone lies against its parent
Matrix OwnAtRest(const Character& character, std::size_t bone) {
  const Matrix own = RestTurn(character.bones[bone]), parent = RestTurn(character.bones[static_cast<std::size_t>(character.bones[bone].parent)]);
  Matrix back = kNoChange; // the other way around
  for (std::size_t i = 0; i < 3; ++i)
    for (std::size_t j = 0; j < 3; ++j)
      back[i][j] = own[j][i];
  return Multiply(parent, back);
}

} // namespace

Matrix BendAtRest(const Character& character, std::size_t bone, float angle) { return Multiply(Around(1, angle), OwnAtRest(character, bone)); }

Matrix TurnAtRest(const Character& character, std::size_t bone, float down, float aside, std::size_t axis, bool isSwapped) {
  const Matrix first = Around(1, down), second = Around(axis, -aside), rest = OwnAtRest(character, bone);
  return isSwapped ? Multiply(Multiply(second, rest), first) : Multiply(Multiply(first, rest), second);
}

std::vector<Matrix> PoseBones(const Character& character, const Animation& animation, float seconds, std::uint32_t carried) {
  return PoseBones(character, TakePose(animation, seconds, carried));
}

Vector JointOf(const Character& character, const std::vector<Matrix>& bones, std::size_t bone) {
  const Vector& move = character.bones[bone].restMove;
  return Transform(bones[bone], {-move[0], -move[1], -move[2]});
}

Vector PlaceOnBone(const Character& character, const std::vector<Matrix>& bones, std::size_t bone, const Vector& point) {
  const auto& [name, parent, offset, restTurn, restMove] = character.bones[bone];
  const auto [x, y, z, w] = restTurn;
  // From the bone to the model at rest: the opposite of what restTurn and restMove do
  const Matrix back = {{{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), -restMove[0]},
                        {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), -restMove[1]},
                        {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), -restMove[2]}}};
  return Transform(bones[bone], Transform(back, point));
}

namespace {

// How a bone lies: its joint, and where two of its axes go
struct Lie {
  Vector place, x, z;
};

Matrix MatrixOf(const Lie& lie) {
  using namespace vector_math;
  const Vector x = Direction(lie.x, {1, 0, 0});
  const Vector z = Direction(lie.z - x * Dot(lie.z, x), {0, 0, 1});
  const Vector y = Cross(z, x);
  return {{{x[0], y[0], z[0], lie.place[0]}, {x[1], y[1], z[1], lie.place[1]}, {x[2], y[2], z[2], lie.place[2]}}};
}

} // namespace

// ClimbingArmIKResolve in PlayerClimb.cpp. There, the back of the hand depends on the direction of the arm alone, which turns
// the glove around when the hand is right above the shoulder.
void HoldOn(const Character& character, std::vector<Matrix>& bones, const Arm& arm, const Vector& target, const Vector& back,
            float amount) {
  using namespace vector_math;
  if (amount <= 0)
    return;
  constexpr float kElbow = 0.2f, kWrist = 0.4f; // where they are on the way
  constexpr float kLong = 0.7f; // the elbow of a shorter arm goes a little to the outside
  const Vector shoulder = JointOf(character, bones, arm.shoulder);
  const Vector reach = target - shoulder;
  const float missing = std::max(kLong - Length(reach), 0.0f);
  const Vector outward = Direction({-reach[2] * arm.outside, reach[1], reach[0] * arm.outside}, {arm.outside, 0, 0});
  const Vector glove = shoulder + reach * kElbow + outward * (missing * kElbow);
  const Vector upper = glove - shoulder, lower = target - glove;
  const struct {
    std::size_t bone;
    Vector place, way;
    bool isGlove;
  } kParts[] = {{arm.shoulder, shoulder, upper, false},
                {arm.elbow, shoulder + upper * kElbow, upper, false},
                {arm.glove, glove, lower, true},
                {arm.wrist, glove + lower * kWrist, lower, true}};
  std::vector<Matrix> changes; // of the parts
  std::vector<int> parts(bones.size(), -1);
  for (const auto& part : kParts) {
    const Matrix before = Multiply(bones[part.bone], *Invert(RestOf(character.bones[part.bone])));
    const auto axis = [&](std::size_t i) { return Vector{before[0][i], before[1][i], before[2][i]}; };
    const Lie old{{before[0][3], before[1][3], before[2][3]}, axis(0), axis(2)};
    // The bones of one arm go along their x, those of the other one against it.
    const Vector x = Direction(part.way, back) * -arm.outside;
    // The upper arm turns only as far as it must.
    const Vector z = part.isGlove ? back * -arm.outside : old.z;
    const auto mix = [&](const Vector& a, const Vector& b) { return a + (b - a) * amount; };
    const Matrix after = MatrixOf({mix(old.place, part.place), mix(old.x, x), mix(old.z, z - x * Dot(z, x))});
    parts[part.bone] = static_cast<int>(changes.size());
    changes.push_back(Multiply(after, *Invert(before)));
  }
  for (std::size_t i = arm.shoulder; i < bones.size(); ++i) { // a parent always comes first
    if (parts[i] < 0 && character.bones[i].parent >= 0)
      parts[i] = parts[static_cast<std::size_t>(character.bones[i].parent)];
    if (parts[i] >= 0)
      bones[i] = Multiply(changes[static_cast<std::size_t>(parts[i])], bones[i]);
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
