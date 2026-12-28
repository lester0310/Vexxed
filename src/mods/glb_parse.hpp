// Internal glTF 2.0 binary (.glb) container, accessor, transform, and material helpers for glb_loader.cpp.
#pragma once

#include "files/character.hpp"
#include "files/film.hpp"
#include "files/materials.hpp"
#include "files/vector.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vexxed::glb_detail {

using json = nlohmann::json;
using Bytes = std::vector<std::uint8_t>;
using Mat4 = std::array<float, 16>; // column-major, as in glTF 2.0

constexpr std::uint8_t kGxTriangles = 0x90;
constexpr std::size_t kMaxGxCorners = 65532; // divisible by 3 and <= 65535

void PutBig16(Bytes& out, std::uint16_t v);
void PutBigFloat(Bytes& out, float v);

Mat4 IdentityMat();
Mat4 MultiplyMat(const Mat4& a, const Mat4& b);
std::optional<Mat4> InvertMat(const Mat4& m);
float Upper3x3Det(const Mat4& m);
Mat4 NormalMat(const Mat4& m);
Vector TransformPoint(const Mat4& m, const Vector& p);
Vector TransformDir(const Mat4& m, const Vector& v);
Vector NormalizeOrUp(const Vector& v);
Mat4 BoneRestToBoneMatrix(const Character::Bone& bone);

struct GlbDocument {
  json doc;
  std::span<const std::uint8_t> bin;

  static std::optional<GlbDocument> Parse(std::span<const std::uint8_t> bytes, std::string& error);

  std::optional<std::span<const std::uint8_t>> ViewBytes(std::size_t viewIndex, std::size_t& stride) const;
  bool ReadFloats(std::size_t accessorIdx, std::size_t expectedComps, std::vector<float>& out,
                  std::size_t& count) const;
  bool ReadInts(std::size_t accessorIdx, std::size_t expectedComps, std::vector<std::uint32_t>& out,
                std::size_t& count) const;
};

struct LoadedMaterials {
  MaterialSet set;
  std::vector<Film> textures;
  std::vector<std::array<std::uint8_t, 4>> baseFactors;
  std::vector<bool> hasBaseTexture;
};

LoadedMaterials ReadGlbMaterials(const GlbDocument& glb, const std::filesystem::path& baseDir);

bool ExpandPrimitiveTriangles(const GlbDocument& glb, const json& prim, std::size_t vertexCount,
                              std::vector<std::array<std::uint32_t, 3>>& out);

struct MeshInstance {
  std::size_t meshIndex = 0;
  std::optional<std::size_t> skinIndex;
  Mat4 world = IdentityMat();
};

void CollectMeshNodes(const json& doc, std::vector<MeshInstance>& out);
std::optional<std::size_t> ParseTargetNameIndex(const std::string& name);
std::optional<std::size_t> MatchJointName(const std::string& name, const std::vector<std::string>& boneNames,
                                          const Character& original);

} // namespace vexxed::glb_detail
