// Reader for the game's fixed models (.mtf): objects and scenery without a skeleton.
//
// The container is that of part_file.hpp. The parts used here, inside FILE > MESH:
//   TYPE        u32, 1 for a fixed model, 2 for a character with a skeleton
//   MTRL        the materials, see materials.hpp
//   VARY        group, a set of vertices: ID, POS, UV0, UV1, RGBA, NORM
//   NODE        group: BBOX the corners of a box; GEOM triangle strips, as commands for the graphics
//               chip; AGEO single triangles that must be drawn from back to front; more NODE groups
// The rules follow static_mesh_resource.cpp of Vexx Decompiled.
#pragma once

#include "materials.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Model : MaterialSet {
  // Lists of values, big-endian as in the file. The strips select from them by number.
  struct Vertices {
    bool shortPositions = false;                 // s16 with 9 bits after the point; otherwise f32
    std::array<bool, 2> shortCoordinates{};      // the same for the texture coordinates
    std::vector<std::uint8_t> positions;         // x, y, z
    std::vector<std::uint8_t> normals;           // 3 x s8
    std::vector<std::uint8_t> colors;            // red, green, blue, opacity
    std::array<std::vector<std::uint8_t>, 2> coordinates; // u, v

    std::size_t Count() const { return positions.size() / (shortPositions ? 6 : 12); }
    std::array<float, 3> Position(std::size_t index) const;
  };
  // Commands for the graphics chip. Every number in them has been checked.
  struct Strips {
    std::size_t material = 0;
    std::size_t vertices = 0;
    std::vector<std::uint8_t> commands;
    std::array<float, 3> low{}, high{}; // corners of the box around them, see MeasurePieces
  };
  struct Triangle {
    struct Corner {
      std::array<float, 3> position, normal;
      std::array<std::uint8_t, 4> color;
      std::array<std::array<float, 2>, 2> coordinates;
    };
    std::size_t material = 0;
    std::array<Corner, 3> corners;
    std::array<float, 3> center;
  };

  struct Detail {
    float size = 0; // threshold from HDR chunk
    std::vector<Strips> strips;
    std::vector<Triangle> triangles;
    std::array<float, 3> trianglesLow{}, trianglesHigh{};
  };

  std::vector<Vertices> vertices;
  std::vector<Strips> strips;
  std::vector<Triangle> triangles; // the ones to draw from back to front
  std::array<float, 3> trianglesLow{}, trianglesHigh{}; // the box around all of them
  std::vector<Detail> details; // simpler LOD meshes (optional LOD chunk)
  std::array<float, 3> low{}, high{}; // corners of the box around the model, if it has any shapes

  static constexpr std::size_t kBaseDetail = static_cast<std::size_t>(-1);
  // CStaticMeshResource::Render: chooses the coarsest LOD whose threshold < `size`, or kBaseDetail for the root mesh.
  std::size_t DetailFor(float size) const;
  const std::vector<Strips>& StripsFor(std::size_t detail) const { return detail < details.size() ? details[detail].strips : strips; }
  const std::vector<Triangle>& TrianglesFor(std::size_t detail) const { return detail < details.size() ? details[detail].triangles : triangles; }

  // Calculates the boxes of the strips and of the triangles. The commands must have been checked.
  void MeasurePieces();

  static constexpr int kVertexFormat = 6; // the one that the commands name

  // Whether the file is a model at all, fixed or with a skeleton.
  static bool IsModel(const std::vector<std::uint8_t>& file);
  static bool HasSkeleton(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid fixed model.
  static std::optional<Model> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

} // namespace vexxed
