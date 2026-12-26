#include "solid_model.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

void Put16(Bytes& out, std::size_t value) {
  out.push_back(static_cast<std::uint8_t>(value >> 8));
  out.push_back(static_cast<std::uint8_t>(value));
}

std::array<std::uint8_t, 4> Color(const CollisionMesh& mesh, const CollisionMesh::Face& face) {
  std::array<float, 3> color = {240, 150, 60};
  if ((mesh.Kinds(face) & CollisionMesh::Face::kSlippery) != 0)
    color = {240, 90, 190};
  else if (face.normal[1] > 0.7f)
    color = {90, 200, 90};
  else if (face.normal[1] < -0.1f)
    color = {80, 130, 230};
  // A little shade, so that the shapes can be told apart
  const float light = 0.75f + 0.15f * face.normal[0] + 0.1f * face.normal[2];
  return {static_cast<std::uint8_t>(color[0] * light), static_cast<std::uint8_t>(color[1] * light),
          static_cast<std::uint8_t>(color[2] * light), 255};
}

} // namespace

Model MakeVisible(const CollisionMesh& mesh) {
  constexpr std::size_t kMostFaces = 65535 / 3; // for each set of vertices, because their numbers have 16 bits
  constexpr std::uint8_t kTriangles = 0x90;     // GX_TRIANGLES
  Model model;
  model.materials.emplace_back();
  for (std::size_t first = 0; first < mesh.faces.size(); first += kMostFaces) {
    const std::size_t count = std::min(kMostFaces, mesh.faces.size() - first);
    Model::Vertices& vertices = model.vertices.emplace_back();
    // The surfaces have neither of these, but every vertex must name one.
    vertices.normals.assign(3, 0);
    vertices.coordinates[0].assign(8, 0);
    vertices.coordinates[1].assign(8, 0);
    Bytes commands = {static_cast<std::uint8_t>(kTriangles | Model::kVertexFormat)};
    Put16(commands, count * 3);
    for (std::size_t i = 0; i < count; ++i) {
      const auto& face = mesh.faces[first + i];
      const auto color = Color(mesh, face);
      vertices.colors.insert(vertices.colors.end(), color.begin(), color.end());
      for (const std::size_t corner : {0, 1, 2}) {
        Put16(commands, vertices.positions.size() / 12);
        Put16(commands, 0);
        Put16(commands, i);
        Put16(commands, 0);
        Put16(commands, 0);
        for (const float value : mesh.corners[face.corners[corner]]) {
          const auto bits = std::bit_cast<std::uint32_t>(value);
          Put16(vertices.positions, bits >> 16);
          Put16(vertices.positions, bits & 0xFFFF);
        }
      }
    }
    commands.resize((commands.size() + 31) / 32 * 32); // the chip reads 32 bytes at a time; 0 does nothing
    model.strips.push_back({0, model.vertices.size() - 1, std::move(commands), {}, {}});
  }
  model.MeasurePieces();
  for (std::size_t i = 0; i < mesh.corners.size(); ++i) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
      const float value = mesh.corners[i][axis];
      model.low[axis] = i == 0 ? value : std::min(model.low[axis], value);
      model.high[axis] = i == 0 ? value : std::max(model.high[axis], value);
    }
  }
  return model;
}

} // namespace vexxed
