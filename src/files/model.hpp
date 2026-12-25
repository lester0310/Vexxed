// Reader for the game's fixed models (.mtf): objects and scenery without a skeleton.
//
// The container is that of part_file.hpp. The parts used here, inside FILE > MESH:
//   TYPE        u32, 1 for a fixed model, 2 for a character with a skeleton
//   MTRL        group: TXTR the name of a texture; TXST how to use a texture; RNST a list of TXST;
//               MTRL a material: s32 flags, f32 opacity, s32 blending, s32 count, u32 number of its RNST
//   VARY        group, a set of vertices: ID, POS, UV0, UV1, RGBA, NORM
//   NODE        group: BBOX the corners of a box; GEOM triangle strips, as commands for the graphics
//               chip; AGEO single triangles that must be drawn from back to front; more NODE groups
// The rules follow static_mesh_resource.cpp and material_manager.cpp of Vexx Decompiled.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Model {
  // One use of a texture. Most materials have several: a picture, baked light, a reflection and so on.
  struct Layer {
    // What the layer does. Other values exist: see render_stage.cpp of Vexx Decompiled.
    enum Kind : std::uint32_t { kPicture = 1, kPicture2 = 2, kLight = 3, kMask = 4, kMask2 = 5, kReflection = 6,
                                kReflection2 = 7, kShinyPicture = 15, kReflection3 = 19 };
    int texture = -1; // number in `textureNames`, or -1
    int coordinates = 0; // which of the two sets of texture coordinates: 0 or 1
    std::uint32_t kind = kPicture;
    float opacity = 1;
    float scaleU = 1, scaleV = 1;
  };
  enum class Blending { Solid = 0, Holes = 1, Transparent = 2 };
  struct Material {
    bool twoSided = false;
    Blending blending = Blending::Solid;
    std::vector<Layer> layers;
  };
  // Lists of values, big-endian as in the file. The strips select from them by number.
  struct Vertices {
    bool shortPositions = false;                 // s16 with 9 bits after the point; otherwise f32
    std::array<bool, 2> shortCoordinates{};      // the same for the texture coordinates
    std::vector<std::uint8_t> positions;         // x, y, z
    std::vector<std::uint8_t> normals;           // 3 x s8
    std::vector<std::uint8_t> colors;            // red, green, blue, opacity
    std::array<std::vector<std::uint8_t>, 2> coordinates; // u, v
  };
  // Commands for the graphics chip. Every number in them has been checked.
  struct Strips {
    std::size_t material = 0;
    std::size_t vertices = 0;
    std::vector<std::uint8_t> commands;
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

  std::vector<std::string> textureNames; // as in the archive
  std::vector<Material> materials;
  std::vector<Vertices> vertices;
  std::vector<Strips> strips;
  std::vector<Triangle> triangles; // the ones to draw from back to front
  std::array<float, 3> low{}, high{}; // corners of the box around the model, if it has any shapes

  static constexpr int kVertexFormat = 6; // the one that the commands name

  // Whether the file is a model at all, fixed or with a skeleton.
  static bool IsModel(const std::vector<std::uint8_t>& file);
  static bool HasSkeleton(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid fixed model.
  static std::optional<Model> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

} // namespace vexxed
