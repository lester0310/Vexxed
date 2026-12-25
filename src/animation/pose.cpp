#include "pose.hpp"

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

Vector Rotate(const Matrix& m, const Vector& v) {
  Vector out;
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
  return out;
}

Vector Transform(const Matrix& m, const Vector& v) {
  Vector out = Rotate(m, v);
  for (std::size_t i = 0; i < 3; ++i)
    out[i] += m[i][3];
  return out;
}

// First `b`, then `a`.
Matrix Multiply(const Matrix& a, const Matrix& b) {
  Matrix out;
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 4; ++column)
      out[row][column] = a[row][0] * b[0][column] + a[row][1] * b[1][column] + a[row][2] * b[2][column];
    out[row][3] += a[row][3];
  }
  return out;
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

std::vector<Matrix> PoseBones(const Character& character, const Animation& animation, float seconds) {
  const float length = animation.Length();
  const float time = length > 0 ? std::fmod(std::max(seconds, 0.0f), length) : 0;
  const float position = time * static_cast<float>(animation.framesPerSecond);
  const std::size_t first = std::min(static_cast<std::size_t>(position), animation.frames - 1);
  const std::size_t second = std::min(first + 1, animation.frames - 1);

  std::vector<Matrix> pose(character.bones.size());
  for (std::size_t i = 0; i < pose.size(); ++i) {
    const auto& bone = character.bones[i];
    const auto key = Blend(animation.keys[first * animation.bones + i], animation.keys[second * animation.bones + i],
                           position - static_cast<float>(first));
    if (bone.parent < 0) {
      // The height above the ground changes, the place on it stays that of the first frame.
      const Vector& start = animation.keys[i].move;
      pose[i] = MakeMatrix(key.turn, {start[0], key.move[1], start[2]});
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

void MoveVertices(const Character& character, const std::vector<Matrix>& bones, std::vector<Character::Vertex>& out) {
  out = character.vertices;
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
