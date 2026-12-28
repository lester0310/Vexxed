// Reads the parts of a binary glTF 2.0 file (.glb): the text, the lists of numbers in it, and where the meshes stand.
// https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
//
// The files come from other programs and can hold anything. All that is read here is checked, except for the types of single values in the
// text: the JSON library throws an exception for a wrong one, which glb_loader.cpp catches.
#pragma once

#include "files/vector.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vexxed::glb {

using Json = nlohmann::json;

// Column by column, as in glTF
using Mat4 = std::array<float, 16>;
inline constexpr Mat4 kIdentity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Mat4 Multiply(const Mat4& a, const Mat4& b); // first `b`, then `a`
std::optional<Mat4> Invert(const Mat4& m);   // nothing if the matrix makes everything flat
Mat4 ForNormals(const Mat4& m);
bool IsMirrored(const Mat4& m);
Vector MovePoint(const Mat4& m, const Vector& p);
Vector TurnVector(const Mat4& m, const Vector& v);

// A part of an object, or null if there is none.
const Json& Get(const Json& object, const char* key);
// An entry of a list, or null.
const Json& Get(const Json& list, std::size_t index);
// A number of something in another list.
std::optional<std::size_t> GetIndex(const Json& object, const char* key);
std::string GetText(const Json& object, const char* key);
// The name of something that has one, for messages.
std::string NameOf(const Json& object, const char* otherwise);

struct Document {
  Json json;
  std::span<const std::uint8_t> data; // points into the file

  static std::optional<Document> Parse(std::span<const std::uint8_t> file, std::string& error);

  std::optional<std::span<const std::uint8_t>> ReadView(std::size_t view) const;
  // A list with `parts` numbers for each entry. Returns nothing if it has another type or does not fit into the file.
  std::optional<std::vector<float>> ReadFloats(std::optional<std::size_t> accessor, std::size_t parts) const;
  std::optional<std::vector<std::uint32_t>> ReadWhole(std::optional<std::size_t> accessor, std::size_t parts) const;
};

struct MeshNode {
  std::size_t mesh = 0;
  std::string name;
  std::optional<std::size_t> skin;
  std::vector<std::size_t> parents; // the numbers of the nodes above it, the closest first
  Mat4 place = kIdentity;
};
struct Nodes {
  std::vector<MeshNode> meshes;                // of the scene that the file shows
  std::vector<std::optional<std::size_t>> parents; // of every node
  std::vector<Mat4> places;                    // of every node
};
Nodes FindNodes(const Json& json);

// The points of a mesh. Every list that is not empty has an entry for each point.
struct Points {
  std::vector<Vector> positions, normals;
  std::array<std::vector<std::array<float, 2>>, 2> coordinates;
  std::vector<std::array<std::uint8_t, 4>> colors;
  std::vector<std::array<std::uint32_t, 4>> joints;
  std::vector<std::array<float, 4>> weights;
};
using Triangle = std::array<std::uint32_t, 3>;

// `primitive`: a part of a mesh with one material
std::optional<Points> ReadPoints(const Document& document, const Json& primitive);
std::vector<Triangle> ReadTriangles(const Document& document, const Json& primitive, std::size_t points);
// Round normals for a mesh that has none.
void AddNormals(Points& points, const std::vector<Triangle>& triangles);

} // namespace vexxed::glb
