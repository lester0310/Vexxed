// What the translations of other_consoles.hpp share. Everything here throws BadFile when a file is damaged; ToGameCube catches it.
#pragma once

#include "console.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed::other {

using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;

struct BadFile {
  const char* message;
};

inline void Check(bool isGood, const char* message = "the file is damaged") {
  if (!isGood)
    throw BadFile{message};
}

// Little-endian numbers
inline View Cut(View data, std::size_t at, std::size_t size) {
  Check(at <= data.size() && size <= data.size() - at, "the file is cut off");
  return data.subspan(at, size);
}
inline std::uint16_t U16(View data, std::size_t at) {
  const View p = Cut(data, at, 2);
  return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}
inline std::uint32_t U32(View data, std::size_t at) {
  const View p = Cut(data, at, 4);
  return p[0] | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[3]} << 24;
}
inline float F32(View data, std::size_t at) { return std::bit_cast<float>(U32(data, at)); }

// Big-endian ones
inline void Put16(Bytes& out, std::size_t value) {
  Check(value <= 0xFFFF, "the file has too many parts");
  out.push_back(static_cast<std::uint8_t>(value >> 8));
  out.push_back(static_cast<std::uint8_t>(value));
}
inline void Put32(Bytes& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out.push_back(static_cast<std::uint8_t>(value >> shift));
}
inline void PutFloat(Bytes& out, float value) { Put32(out, std::bit_cast<std::uint32_t>(value)); }
inline void Put(Bytes& out, View data) { out.insert(out.end(), data.begin(), data.end()); }

// Turns around each number of `width` bytes. What is left at the end stays as it is.
Bytes Turn(View data, std::size_t width = 4);

// The parts of a compiled text, after its four bytes at the front. `outer`: the name of the part that they are in
void TurnText(View data, Bytes& out, Console console, std::string_view outer = {}, int level = 0);

struct Part {
  std::string name;
  int parent = -1;
  View data;
};
std::vector<Part> ReadParts(View file);
int Find(const std::vector<Part>& parts, int parent, std::string_view name); // -1: there is none
View Data(const std::vector<Part>& parts, int parent, std::string_view name); // must exist

// Makes a part file of the GameCube
class PartWriter {
public:
  int Group(std::string_view name, int parent);
  int Add(std::string_view name, int parent, Bytes data);
  Bytes Finish() const;

private:
  struct Written {
    std::string name;
    int parent;
    bool isGroup;
    Bytes data;
  };
  std::vector<Written> m_parts;
};

// Parts that are the same on both consoles: MTRL inside MESH, COLL inside FILE, and TYPE and so on
void CopyMaterials(const std::vector<Part>& parts, PartWriter& out, int mesh);
void CopyCollision(const std::vector<Part>& parts, PartWriter& out, int file);
// The part AGEO: triangles that are drawn from back to front. `putColor`: writes one colour with red first
void CopyTriangles(const std::vector<Part>& parts, PartWriter& out, int mesh, void (*putColor)(Bytes& out, View color));
void CopySkeleton(const std::vector<Part>& parts, PartWriter& out, int mesh);

// A model without a skeleton
struct ModelVertex {
  // As on the GameCube: the place, the normal, the colour, and the coordinates for both textures. The rest of each is 0.
  static constexpr std::size_t kPlace = 0, kNormal = 1, kColor = 2, kCoordinates = 3, kValues = 5;
  static constexpr std::array<std::size_t, kValues> kSizes = {12, 3, 4, 8, 8};
  std::array<std::array<std::uint8_t, 12>, kValues> values{};

  void Set(std::size_t value, View data);
  void SetNormal(std::array<float, 3> normal);
};
struct ModelPiece {
  std::uint32_t material = 0;
  const std::vector<ModelVertex>* vertices = nullptr;
  std::vector<std::vector<std::uint32_t>> strips; // numbers of vertices
  std::vector<std::uint32_t> triangles;           // three for each
};
// Writes the parts VARY and GEOM. The graphics card gets the whole list of vertices of each piece that can be seen. So every piece
// has a small list of its own, with each value only once, and a large one becomes several. `parts`: the file, for its materials
void WritePieces(const std::vector<Part>& parts, PartWriter& out, int mesh, const std::vector<ModelPiece>& pieces);

// A model with a skeleton. Vertices can be in any order.
struct SkinVertex {
  std::array<float, 3> position{}, normal{};
  std::array<float, 2> coordinates{};
  std::array<std::uint16_t, 3> bones{};
  std::array<float, 3> weights{}; // together 1; 0: the bone does not count
  int moved = -1;                 // its number in the targets for facial expressions
};
struct SkinPiece {
  std::uint32_t material = 0;
  std::vector<std::uint32_t> triangles;           // three numbers of vertices for each
  std::vector<std::vector<std::uint32_t>> strips; // numbers of vertices
};
struct SkinTarget {
  std::vector<std::array<float, 3>> moves; // for each `moved`
};
Bytes WriteSkin(const std::vector<Part>& parts, const std::vector<SkinVertex>& vertices, const std::vector<SkinPiece>& pieces,
                const std::vector<SkinTarget>& targets);

// A picture as the GameCube has it. `rgba`: 4 bytes for each point, from the top left
struct PictureLevel {
  std::size_t width = 0, height = 0;
  Bytes data; // in blocks, as the graphics chip of the GameCube wants them
};
Bytes ToBlocks(std::size_t width, std::size_t height, const Bytes& rgba);
enum class PictureFormat : std::uint8_t { Rgba8 = 44, Cmpr = 48 };
// `hasLevels`: false if the file has only the largest size
Bytes WritePicture(PictureFormat format, const std::vector<PictureLevel>& levels, bool hasLevels);

Bytes XboxTexture(View file);
Bytes XboxModel(const std::vector<Part>& parts);
Bytes XboxSkin(const std::vector<Part>& parts);
Bytes Ps2Texture(View file);
Bytes Ps2Model(const std::vector<Part>& parts);
Bytes Ps2Skin(const std::vector<Part>& parts);

} // namespace vexxed::other
