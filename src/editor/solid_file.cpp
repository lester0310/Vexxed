#include "solid_file.hpp"

#include "files/other_consoles_parts.hpp"
#include "files/vector.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;
using Bytes = std::vector<std::uint8_t>;
using Node = CollisionMesh::Node;

void Little(Bytes& out, std::uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void Big(Bytes& out, std::uint32_t value) {
  for (int i = 4; i-- > 0;)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void Float(Bytes& out, float value) { Big(out, std::bit_cast<std::uint32_t>(value)); }

// Whether a triangle and a box touch. They do not if one of 13 directions separates them.
bool Touches(const std::array<Vector, 3>& corners, const Vector& low, const Vector& high) {
  const Vector middle = (low + high) * 0.5f, half = (high - low) * 0.5f;
  const std::array<Vector, 3> p = {corners[0] - middle, corners[1] - middle, corners[2] - middle};
  const auto separates = [&](const Vector& axis) {
    const auto [least, most] = std::minmax({Dot(p[0], axis), Dot(p[1], axis), Dot(p[2], axis)});
    const float reach = half[0] * std::fabs(axis[0]) + half[1] * std::fabs(axis[1]) + half[2] * std::fabs(axis[2]);
    return least > reach || most < -reach;
  };
  constexpr std::array<Vector, 3> kAxes = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  if (separates(kAxes[0]) || separates(kAxes[1]) || separates(kAxes[2]) || separates(Cross(p[1] - p[0], p[2] - p[0])))
    return false;
  for (std::size_t i = 0; i < 3; ++i)
    for (const Vector& axis : kAxes)
      if (separates(Cross(p[(i + 1) % 3] - p[i], axis)))
        return false;
  return true;
}

// Points of different triangles that are meant to be the same one get the same number.
std::vector<std::uint32_t> JoinCorners(const std::vector<Vector>& corners) {
  constexpr float kStep = 512; // 2 mm
  std::map<std::array<std::int64_t, 3>, std::uint32_t> known;
  std::vector<std::uint32_t> out;
  out.reserve(corners.size());
  for (const Vector& corner : corners) {
    std::array<std::int64_t, 3> key;
    for (std::size_t i = 0; i < 3; ++i)
      key[i] = std::llround(static_cast<double>(corner[i]) * kStep);
    out.push_back(known.try_emplace(key, static_cast<std::uint32_t>(known.size())).first->second);
  }
  return out;
}

} // namespace

void MarkSmoothEdges(CollisionMesh& mesh) {
  constexpr std::uint32_t kEdge = 0x40000000, kCorner = 0x08000000, kAll = 0x7E000000;
  constexpr float kFlat = 0.01f; // the sine of the angle: about half a degree
  const auto numbers = JoinCorners(mesh.corners);
  struct Side {
    std::size_t face = 0, edge = 0, count = 0;
  };
  std::map<std::pair<std::uint32_t, std::uint32_t>, Side> sides;
  for (std::size_t i = 0; i < mesh.faces.size(); ++i) {
    mesh.faces[i].flags &= ~kAll;
    for (std::size_t edge = 0; edge < 3; ++edge) {
      Side& side = sides[{numbers[mesh.faces[i].corners[edge]], numbers[mesh.faces[i].corners[(edge + 1) % 3]]}];
      side = {i, edge, side.count + 1};
    }
  }
  std::vector<bool> isSharp(mesh.corners.size()); // by the joined numbers
  for (const auto& [ends, side] : sides) {
    CollisionMesh::Face& face = mesh.faces[side.face];
    const auto other = sides.find({ends.second, ends.first});
    bool isSmooth = false;
    if (side.count == 1 && other != sides.end() && other->second.count == 1) {
      const CollisionMesh::Face& beside = mesh.faces[other->second.face];
      const Vector away = mesh.corners[beside.corners[(other->second.edge + 2) % 3]] - mesh.corners[face.corners[side.edge]];
      const Vector along = Direction(mesh.corners[face.corners[(side.edge + 1) % 3]] - mesh.corners[face.corners[side.edge]], {});
      const float distance = Length(away - along * Dot(away, along)); // of the far corner from the edge
      isSmooth = distance > 0 && Dot(away, face.normal) >= -kFlat * distance;
    }
    if (isSmooth)
      face.flags |= kEdge >> side.edge;
    else
      isSharp[ends.first] = isSharp[ends.second] = true;
  }
  for (CollisionMesh::Face& face : mesh.faces)
    for (std::size_t i = 0; i < 3; ++i)
      if (!isSharp[numbers[face.corners[i]]])
        face.flags |= kCorner >> i;
}

void BuildTree(CollisionMesh& mesh) {
  constexpr std::size_t kEnough = 40; // like the game's own files, which have 60 at most
  constexpr float kSmallest = 1, kMargin = 0.05f;
  constexpr int kDeepest = 10;
  mesh.nodes.clear();
  mesh.faceLists.clear();
  if (mesh.faces.empty())
    return;
  constexpr float kFar = std::numeric_limits<float>::max();
  Vector low = {kFar, kFar, kFar}, high = low * -1.0f;
  for (const CollisionMesh::Face& face : mesh.faces)
    for (const std::uint32_t corner : face.corners)
      for (std::size_t i = 0; i < 3; ++i) {
        low[i] = std::min(low[i], mesh.corners[corner][i]);
        high[i] = std::max(high[i], mesh.corners[corner][i]);
      }
  float size = 0;
  for (std::size_t i = 0; i < 3; ++i)
    size = std::max(size, high[i] - low[i]);
  size += 2 * kMargin + size / 1024; // nothing lies exactly on its outside
  const Vector middle = (low + high) * 0.5f, half = {size / 2, size / 2, size / 2};

  struct Waiting {
    std::size_t node;
    std::vector<std::uint32_t> faces;
    int depth;
  };
  std::deque<Waiting> waiting;
  mesh.nodes.push_back({middle - half, middle + half, {}, 0, 0});
  waiting.push_back({0, {}, 0});
  for (std::uint32_t i = 0; i < mesh.faces.size(); ++i)
    waiting.front().faces.push_back(i);
  while (!waiting.empty()) {
    const Waiting now = std::move(waiting.front());
    waiting.pop_front();
    const Node node = mesh.nodes[now.node];
    const float eighth = (node.high[0] - node.low[0]) / 2;
    std::array<std::vector<std::uint32_t>, 8> parts;
    bool helps = false;
    if (now.faces.size() > kEnough && eighth >= kSmallest && now.depth < kDeepest) {
      for (std::size_t i = 0; i < 8; ++i) {
        const Vector from = {node.low[0] + (i & 1 ? eighth : 0), node.low[1] + (i & 2 ? eighth : 0), node.low[2] + (i & 4 ? eighth : 0)};
        const Vector margin = {kMargin, kMargin, kMargin}, to = from + Vector{eighth, eighth, eighth};
        for (const std::uint32_t face : now.faces) {
          const auto& corners = mesh.faces[face].corners;
          if (Touches({mesh.corners[corners[0]], mesh.corners[corners[1]], mesh.corners[corners[2]]}, from - margin, to + margin))
            parts[i].push_back(face);
        }
        helps = helps || parts[i].size() < now.faces.size();
      }
    }
    if (!helps) {
      mesh.nodes[now.node].firstFace = static_cast<std::uint32_t>(mesh.faceLists.size());
      mesh.nodes[now.node].faces = static_cast<std::uint32_t>(now.faces.size());
      mesh.faceLists.insert(mesh.faceLists.end(), now.faces.begin(), now.faces.end());
      continue;
    }
    for (std::size_t i = 0; i < 8; ++i) {
      if (parts[i].empty())
        continue;
      const Vector from = {node.low[0] + (i & 1 ? eighth : 0), node.low[1] + (i & 2 ? eighth : 0), node.low[2] + (i & 4 ? eighth : 0)};
      mesh.nodes[now.node].children.push_back(static_cast<std::uint32_t>(mesh.nodes.size()));
      waiting.push_back({mesh.nodes.size(), std::move(parts[i]), now.depth + 1});
      mesh.nodes.push_back({from, from + Vector{eighth, eighth, eighth}, {}, 0, 0});
    }
  }
}

std::vector<std::uint8_t> WriteSolidFile(const CollisionMesh& mesh, const std::string& materials) {
  other::PartWriter out;
  const int file = out.Group("FILE", -1);
  Bytes kind;
  Big(kind, 1);
  out.Add("TYPE", out.Group("MESH", file), std::move(kind));
  if (mesh.faces.empty() || mesh.nodes.empty())
    return out.Finish();

  const int collision = out.Group("COLL", file);
  if (!materials.empty())
    out.Add("MTRL", collision, Bytes(materials.begin(), materials.end()));
  const int group = out.Group("STAT", collision);
  Bytes corners, box, faces, lists, nodes;
  for (const Vector& corner : mesh.corners)
    for (const float value : corner)
      Float(corners, value);
  for (std::size_t i = 0; i < 3; ++i) {
    Float(box, mesh.nodes[0].low[i]);
    Float(box, mesh.nodes[0].high[i]);
  }
  Big(faces, static_cast<std::uint32_t>(mesh.faces.size()));
  for (const CollisionMesh::Face& face : mesh.faces) {
    Little(faces, face.flags, 4);
    for (const std::uint32_t corner : face.corners)
      Little(faces, corner, 2);
    for (const std::uint32_t corner : face.corners)
      Little(faces, corner >> 16, 1);
  }
  Big(lists, static_cast<std::uint32_t>(mesh.faceLists.size()));
  for (const std::uint32_t face : mesh.faceLists)
    Little(lists, face, mesh.faces.size() > 65535 ? 3 : 2);
  Big(nodes, static_cast<std::uint32_t>(mesh.nodes.size()));
  for (const Node& node : mesh.nodes) {
    if (node.children.empty()) {
      Little(nodes, node.faces & 0xFFFF, 4);
      Little(nodes, (node.firstFace & 0xFFFFFF) | (node.faces >> 16) << 24, 4);
      continue;
    }
    const bool isLong = node.children.back() > 65535;
    std::uint32_t head = static_cast<std::uint32_t>(node.children.size()) << 28 | (isLong ? 0x0F000000u : 0);
    for (const std::uint32_t child : node.children) {
      std::uint32_t place = 0; // which of the eight
      for (std::size_t i = 0; i < 3; ++i)
        place |= mesh.nodes[child].low[i] > node.low[i] ? 1u << i : 0;
      head |= 0x10000u << place;
    }
    Little(nodes, head, 4);
    for (const std::uint32_t child : node.children)
      Little(nodes, child, isLong ? 3 : 2);
  }
  out.Add("Vect", group, std::move(corners));
  // CCollisionOctree::Load of the original also wants the box that just holds all corners.
  Bytes bounds;
  for (std::size_t i = 0; i < 3; ++i) {
    float low = mesh.corners.empty() ? 0 : mesh.corners[0][i], high = low;
    for (const Vector& corner : mesh.corners) {
      low = std::min(low, corner[i]);
      high = std::max(high, corner[i]);
    }
    Float(bounds, low);
    Float(bounds, high);
  }
  out.Add("Boun", group, std::move(bounds));
  out.Add("SBou", group, std::move(box));
  out.Add("Face", group, std::move(faces));
  out.Add("FaLi", group, std::move(lists));
  out.Add("OcNo", group, std::move(nodes));
  return out.Finish();
}

} // namespace vexxed::editor
