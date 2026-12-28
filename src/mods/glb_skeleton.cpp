#include "mods/glb_skeleton.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed::glb {
namespace {

using namespace vector_math;
using Turn = std::array<float, 4>;

std::string ToSmall(std::string text) {
  for (char& c : text)
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  return text;
}

Mat4 ToMatrix(const Turn& q, const Vector& move) {
  const Vector axis{q[0], q[1], q[2]};
  const auto turn = [&](const Vector& v) {
    const Vector side = Cross(axis, v) * 2.0f;
    return v + side * q[3] + Cross(axis, side);
  };
  const Vector x = turn({1, 0, 0}), y = turn({0, 1, 0}), z = turn({0, 0, 1});
  return {x[0], x[1], x[2], 0, y[0], y[1], y[2], 0, z[0], z[1], z[2], 0, move[0], move[1], move[2], 1};
}

// The way from the character at rest to the bone: first the move, then the turn.
Mat4 ToBone(const Character::Bone& bone) {
  Turn turn = bone.restTurn;
  const float length = std::sqrt(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3]);
  for (float& value : turn)
    value = length > 0 ? value / length : 0;
  if (!(length > 0))
    turn[3] = 1;
  return Multiply(ToMatrix(turn, {0, 0, 0}), ToMatrix({0, 0, 0, 1}, bone.restMove));
}

// Pairs of points that should meet
struct Pair {
  Vector from, to;
};

float FindError(const Mat4& place, const std::vector<Pair>& pairs) {
  float sum = 0;
  for (const Pair& pair : pairs)
    sum += Length(MovePoint(place, pair.from) - pair.to);
  return sum / static_cast<float>(pairs.size());
}

// The turn, size and move that bring the points closest together. B. K. P. Horn, "Closed-form solution of absolute orientation using unit
// quaternions": the turn is the vector that a certain matrix of 4x4 numbers stretches the most.
Mat4 Fit(const std::vector<Pair>& pairs) {
  Vector from{}, to{};
  for (const Pair& pair : pairs) {
    from = from + pair.from * (1 / static_cast<float>(pairs.size()));
    to = to + pair.to * (1 / static_cast<float>(pairs.size()));
  }
  std::array<std::array<double, 3>, 3> s{};
  double fromSize = 0, toSize = 0;
  for (const Pair& pair : pairs) {
    const Vector a = pair.from - from, b = pair.to - to;
    fromSize += Dot(a, a);
    toSize += Dot(b, b);
    for (std::size_t i = 0; i < 3; ++i)
      for (std::size_t j = 0; j < 3; ++j)
        s[i][j] += double{a[i]} * b[j];
  }
  if (!(fromSize > 0) || !(toSize > 0))
    return ToMatrix({0, 0, 0, 1}, to - from);
  // The numbers for w, x, y, z. The part on the diagonal makes all stretches positive, so that repeating finds the largest.
  const double more = std::sqrt(fromSize * toSize) * 2;
  const double n[4][4] = {{s[0][0] + s[1][1] + s[2][2] + more, s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]},
                          {s[1][2] - s[2][1], s[0][0] - s[1][1] - s[2][2] + more, s[0][1] + s[1][0], s[2][0] + s[0][2]},
                          {s[2][0] - s[0][2], s[0][1] + s[1][0], s[1][1] - s[0][0] - s[2][2] + more, s[1][2] + s[2][1]},
                          {s[0][1] - s[1][0], s[2][0] + s[0][2], s[1][2] + s[2][1], s[2][2] - s[0][0] - s[1][1] + more}};
  std::array<double, 4> best{0.5, 0.41, 0.53, 0.55};
  for (int round = 0; round < 2000; ++round) {
    std::array<double, 4> next{};
    double length = 0;
    for (std::size_t i = 0; i < 4; ++i) {
      for (std::size_t j = 0; j < 4; ++j)
        next[i] += n[i][j] * best[j];
      length += next[i] * next[i];
    }
    for (std::size_t i = 0; i < 4; ++i)
      best[i] = next[i] / std::sqrt(length);
  }
  Mat4 out = ToMatrix({static_cast<float>(best[1]), static_cast<float>(best[2]), static_cast<float>(best[3]), static_cast<float>(best[0])}, {0, 0, 0});
  const auto size = static_cast<float>(std::sqrt(toSize / fromSize));
  for (std::size_t i = 0; i < 12; ++i)
    out[i] *= size;
  const Vector move = to - TurnVector(out, from);
  std::copy(move.begin(), move.end(), out.begin() + 12);
  return out;
}

} // namespace

Skeleton::Skeleton(const Document& document, const Nodes& nodes, const Character& original, const std::vector<std::string>& boneNames)
    : m_document(document), m_nodes(nodes), m_original(original) {
  for (std::size_t i = 0; i < original.bones.size(); ++i) {
    m_names.push_back(i < boneNames.size() ? ToSmall(boneNames[i]) : std::string());
    m_toBones.push_back(ToBone(original.bones[i]));
  }
}

std::optional<std::uint16_t> Skeleton::FindBone(const std::string& given) const {
  if (given.empty())
    return std::nullopt;
  const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
  const auto find = [&](const std::string& name) -> std::optional<std::uint16_t> {
    const std::string small = ToSmall(name);
    if (const auto found = std::find(m_names.begin(), m_names.end(), small); found != m_names.end())
      return static_cast<std::uint16_t>(found - m_names.begin());
    if (small.starts_with("bone")) {
      const std::string number = small.substr(small.starts_with("bone_") ? 5 : 4);
      if (!number.empty() && number.size() <= 4 && std::all_of(number.begin(), number.end(), isDigit) && std::stoul(number) < m_names.size())
        return static_cast<std::uint16_t>(std::stoul(number));
    }
    const std::uint32_t sum = Crc32(name.data(), name.size()); // the game's own name
    for (std::size_t i = 0; i < m_original.bones.size(); ++i)
      if (sum != 0 && m_original.bones[i].nameCrc == sum)
        return static_cast<std::uint16_t>(i);
    return std::nullopt;
  };
  if (const auto found = find(given))
    return found;
  // Blender adds .001 to a name that exists already.
  const bool isCopy = given.size() > 4 && given[given.size() - 4] == '.' && std::all_of(given.end() - 3, given.end(), isDigit);
  return isCopy ? find(given.substr(0, given.size() - 4)) : std::nullopt;
}

// Each joint alone tells the way, if the other program has left the axes of the bones as they were. Blender can turn them. Then the places
// of all joints together tell it.
Mat4 Skeleton::FindPlace(const std::vector<std::optional<std::uint16_t>>& bones, const std::vector<Mat4>& toJoints) const {
  std::vector<Pair> pairs;
  std::vector<Mat4> ways;
  for (std::size_t i = 0; i < bones.size(); ++i) {
    const auto fromJoint = bones[i] ? Invert(toJoints[i]) : std::nullopt;
    const auto fromBone = bones[i] ? Invert(m_toBones[*bones[i]]) : std::nullopt;
    if (!fromJoint || !fromBone)
      continue;
    pairs.push_back({MovePoint(*fromJoint, {0, 0, 0}), MovePoint(*fromBone, {0, 0, 0})});
    ways.push_back(Multiply(*fromBone, toJoints[i]));
  }
  if (ways.empty())
    return kHalfTurn;
  Mat4 best = ways[0];
  float error = FindError(best, pairs);
  for (std::size_t i = 1; i < ways.size(); ++i)
    if (const float other = FindError(ways[i], pairs); other < error * 0.99f) { // the first ones, closer to the root, are more exact
      best = ways[i];
      error = other;
    }
  float size = 0;
  for (const Pair& pair : pairs)
    size = std::max(size, Length(pair.to - pairs[0].to));
  if (error <= size * 0.002f || pairs.size() < 3)
    return best;
  const Mat4 fitted = Fit(pairs);
  return FindError(fitted, pairs) < error * 0.7f ? fitted : best;
}

std::optional<Skin> Skeleton::ReadSkin(std::size_t number, std::vector<std::string>& warnings, std::string& error) const {
  const Json& skin = Get(Get(m_document.json, "skins"), number);
  std::vector<std::size_t> joints;
  for (const Json& joint : Get(skin, "joints"))
    joints.push_back(joint.is_number_unsigned() ? joint.get<std::size_t>() : m_nodes.places.size());
  if (joints.empty()) {
    error = "the skeleton has no bones";
    return std::nullopt;
  }
  const Json& nodes = Get(m_document.json, "nodes");
  std::vector<std::optional<std::uint16_t>> bones;
  for (const std::size_t joint : joints)
    bones.push_back(FindBone(GetText(Get(nodes, joint), "name")));
  if (std::none_of(bones.begin(), bones.end(), [](const auto& bone) { return bone.has_value(); })) {
    if (joints.size() != m_original.bones.size()) {
      error = "no bone has the name of one of the game's: start from the character that Vexxed Explorer exports, and keep its bones";
      return std::nullopt;
    }
    warnings.push_back("The names of the bones are not those of the game. They are used in their order.");
    for (std::size_t i = 0; i < joints.size(); ++i)
      bones[i] = static_cast<std::uint16_t>(i);
  }

  std::vector<Mat4> toJoints(joints.size(), kIdentity); // the default of glTF
  if (const auto values = m_document.ReadFloats(GetIndex(skin, "inverseBindMatrices"), 16); values && values->size() >= joints.size() * 16)
    for (std::size_t i = 0; i < joints.size(); ++i)
      std::copy_n(values->begin() + static_cast<std::ptrdiff_t>(i * 16), 16, toJoints[i].begin());
  Skin out;
  out.toGame = FindPlace(bones, toJoints);

  // A bone that the game does not have moves with the closest one above it.
  std::string unknown;
  std::size_t count = 0;
  for (std::size_t i = 0; i < joints.size(); ++i) {
    if (!bones[i]) {
      auto above = joints[i] < m_nodes.parents.size() ? m_nodes.parents[joints[i]] : std::nullopt;
      for (; above && !bones[i]; above = m_nodes.parents[*above])
        bones[i] = FindBone(GetText(Get(nodes, *above), "name"));
      if (++count <= 5)
        unknown += (count > 1 ? ", " : "") + NameOf(Get(nodes, joints[i]), "one without a name");
    }
    out.bones.push_back(bones[i].value_or(0));
  }
  if (count > 0)
    warnings.push_back("The game does not know " + std::string(count == 1 ? "this bone" : "these bones") + ": " + unknown +
                       (count > 5 ? " and " + std::to_string(count - 5) + " more" : "") + ". What follows it moves with the bone above.");
  return out;
}

std::optional<Skin> Skeleton::Place(const MeshNode& node, const std::function<const Skin*(std::size_t)>& getSkin) const {
  const Json& skins = Get(m_document.json, "skins");
  for (const std::size_t above : node.parents)
    for (std::size_t i = 0; i < (skins.is_array() ? skins.size() : 0); ++i) {
      const Json& joints = Get(skins[i], "joints");
      const auto joint = std::find(joints.begin(), joints.end(), Json(above));
      if (joint == joints.end())
        continue;
      const auto at = static_cast<std::size_t>(joint - joints.begin());
      const Skin* skin = getSkin(i);
      const auto toNode = Invert(m_nodes.places[above]);
      if (!skin || !toNode)
        continue;
      Mat4 toJoint = kIdentity;
      if (const auto values = m_document.ReadFloats(GetIndex(skins[i], "inverseBindMatrices"), 16); values && values->size() >= (at + 1) * 16)
        std::copy_n(values->begin() + static_cast<std::ptrdiff_t>(at * 16), 16, toJoint.begin());
      if (const auto fromJoint = Invert(toJoint))
        return Skin{{skin->bones[at]}, Multiply(skin->toGame, Multiply(*fromJoint, Multiply(*toNode, node.place)))};
    }
  return std::nullopt;
}

} // namespace vexxed::glb
