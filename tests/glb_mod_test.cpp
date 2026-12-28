// Tests for .glb model/character mod import, .png texture decoding/tiling, and mod override resolution.
#include "animation/face.hpp"
#include "animation/pose.hpp"
#include "files/character.hpp"
#include "files/game_files.hpp"
#include "files/model.hpp"
#include "files/texture.hpp"
#include "files/tree_archive.hpp"
#include "mods/glb_loader.hpp"
#include "mods/png_texture.hpp"
#include "tools/gltf.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace vexxed;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition)                                                               \
  do {                                                                                 \
    if (!(condition)) {                                                                \
      std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition);                      \
      ++failures;                                                                      \
    }                                                                                  \
  } while (false)

static bool IsNear(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

static std::array<std::uint8_t, 4> SampleRgba8(const Texture& tex, std::uint32_t x, std::uint32_t y) {
  const std::uint32_t tilesX = (tex.width + 3u) / 4u;
  const std::size_t tile = (static_cast<std::size_t>(y / 4u) * tilesX + (x / 4u)) * 64u;
  const std::size_t idx = (y % 4u) * 4u + (x % 4u);
  const std::uint8_t a = tex.pixels[tile + idx * 2u];
  const std::uint8_t r = tex.pixels[tile + idx * 2u + 1u];
  const std::uint8_t g = tex.pixels[tile + 32u + idx * 2u];
  const std::uint8_t b = tex.pixels[tile + 32u + idx * 2u + 1u];
  return {r, g, b, a};
}

static std::vector<std::uint8_t> MakeArchive(const std::string& name, const std::string& content) {
  std::vector<std::uint8_t> data;
  const auto push32 = [&](std::uint32_t v) {
    data.push_back(static_cast<std::uint8_t>(v >> 24));
    data.push_back(static_cast<std::uint8_t>(v >> 16));
    data.push_back(static_cast<std::uint8_t>(v >> 8));
    data.push_back(static_cast<std::uint8_t>(v));
  };
  push32(1);
  push32(20);
  push32(static_cast<std::uint32_t>(content.size()));
  const std::string clean = CleanFileName(name);
  push32(Crc32(clean.data(), clean.size()));
  push32(Crc32(content.data(), content.size()));
  data.insert(data.end(), content.begin(), content.end());
  return data;
}

static void TestTextureTilingAndDownsample() {
  // 4x4 distinct pixel pattern
  std::vector<std::uint8_t> rgba(4 * 4 * 4);
  for (std::uint32_t y = 0; y < 4; ++y)
    for (std::uint32_t x = 0; x < 4; ++x) {
      const std::size_t i = (y * 4 + x) * 4;
      rgba[i + 0] = static_cast<std::uint8_t>(x * 60 + 10);
      rgba[i + 1] = static_cast<std::uint8_t>(y * 50 + 20);
      rgba[i + 2] = static_cast<std::uint8_t>((x + y) * 30);
      rgba[i + 3] = static_cast<std::uint8_t>(200 + x * 10);
    }
  const Texture tex = TileRgba8Texture(rgba, 4, 4);
  CHECK(tex.format == Texture::Format::RGBA8);
  CHECK(tex.width == 4 && tex.height == 4);
  CHECK(tex.levels == 3); // 4x4, 2x2, 1x1
  const std::size_t expectedSize =
      TextureLevelSize(Texture::Format::RGBA8, 4, 4) +
      TextureLevelSize(Texture::Format::RGBA8, 2, 2) +
      TextureLevelSize(Texture::Format::RGBA8, 1, 1);
  CHECK(tex.pixels.size() == expectedSize);
  for (std::uint32_t y = 0; y < 4; ++y)
    for (std::uint32_t x = 0; x < 4; ++x) {
      const auto p = SampleRgba8(tex, x, y);
      CHECK(p[0] == static_cast<std::uint8_t>(x * 60 + 10));
      CHECK(p[1] == static_cast<std::uint8_t>(y * 50 + 20));
      CHECK(p[2] == static_cast<std::uint8_t>((x + y) * 30));
      CHECK(p[3] == static_cast<std::uint8_t>(200 + x * 10));
    }

  // Non-power-of-two gets 1 mip level
  std::vector<std::uint8_t> npot(6 * 4 * 4, 0x80);
  const Texture npotTex = TileRgba8Texture(npot, 6, 4);
  CHECK(npotTex.width == 6 && npotTex.height == 4 && npotTex.levels == 1);

  // Oversized texture (>1024) downsamples to fit GX's 10-bit size fields
  std::vector<std::uint8_t> big(2048 * 512 * 4, 0xCC);
  const Texture down = TileRgba8Texture(big, 2048, 512);
  CHECK(down.width == 1024 && down.height == 256);
  const auto sample = SampleRgba8(down, 0, 0);
  CHECK(sample[0] == 0xCC && sample[1] == 0xCC && sample[2] == 0xCC && sample[3] == 0xCC);

  // Solid color helper
  const Texture solid = SolidColorTexture({12, 34, 56, 78});
  CHECK(solid.width == 4 && solid.height == 4);
  const auto sp = SampleRgba8(solid, 2, 3);
  CHECK(sp[0] == 12 && sp[1] == 34 && sp[2] == 56 && sp[3] == 78);

  // Invalid PNG bytes rejected cleanly
  std::string err;
  const std::vector<std::uint8_t> badPng = {1, 2, 3, 4, 5, 6, 7, 8};
  CHECK(!DecodePngTexture(badPng, err).has_value());
  CHECK(!err.empty());
}

static void TestFindModOverride() {
  const fs::path temp = fs::temp_directory_path() / "vexxed_glb_override_test";
  std::error_code ec;
  fs::remove_all(temp, ec);

  const fs::path modA = temp / "01-base";
  const fs::path modB = temp / "02-hd";
  fs::create_directories(modA / "data/actors/jinx");
  fs::create_directories(modB / "data/actors/jinx");
  fs::create_directories(modA / "data/textures");
  {
    std::ofstream(modA / "data/actors/jinx/jinx_model.glb", std::ios::binary) << "A";
    std::ofstream(modB / "data/actors/jinx/jinx_model.glb", std::ios::binary) << "B";
    std::ofstream(modA / "data/textures/wall.png", std::ios::binary) << "PNG";
  }

  const auto archiveData = MakeArchive("data\\actors\\jinx\\jinx_model.atf", "orig");
  std::string err;
  auto archive = TreeArchive::Open(
      [&](std::uint32_t off, void* out, std::uint32_t sz) {
        if (off + sz > archiveData.size())
          return false;
        std::copy_n(archiveData.data() + off, sz, static_cast<std::uint8_t*>(out));
        return true;
      },
      static_cast<std::uint32_t>(archiveData.size()), err);
  CHECK(archive.has_value());
  GameFiles files(std::move(*archive));
  CHECK(!FindModOverride(files, "data\\actors\\jinx\\jinx_model.atf", ".glb").has_value());

  files.AddModFolder(modA);
  auto hit = FindModOverride(files, "data\\actors\\jinx\\jinx_model.atf", ".glb");
  CHECK(hit.has_value() && *hit == modA / "data/actors/jinx/jinx_model.glb");
  auto texHit = FindModOverride(files, "DATA/TEXTURES/WALL.TGAX", ".png");
  CHECK(texHit.has_value() && *texHit == modA / "data/textures/wall.png");

  // Higher-priority mod wins
  files.AddModFolder(modB);
  hit = FindModOverride(files, "data\\actors\\jinx\\jinx_model.atf", ".glb");
  CHECK(hit.has_value() && *hit == modB / "data/actors/jinx/jinx_model.glb");

  // Traversal rejected
  CHECK(!FindModOverride(files, "..\\secret.atf", ".glb").has_value());
  CHECK(!FindModOverride(files, "data\\..\\secret.atf", ".glb").has_value());

  fs::remove_all(temp, ec);
}

static Model MakeTestModel() {
  const auto pushFloat = [](std::vector<std::uint8_t>& out, float v) {
    const auto bits = std::bit_cast<std::uint32_t>(v);
    for (int s = 24; s >= 0; s -= 8)
      out.push_back(static_cast<std::uint8_t>(bits >> s));
  };
  Model model;
  auto& set = model.vertices.emplace_back();
  for (float v : {0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 3.0f, 0.0f})
    pushFloat(set.positions, v);
  set.normals = {0, 0, 64};
  set.colors = {200, 150, 100, 255};
  pushFloat(set.coordinates[0], 0.25f);
  pushFloat(set.coordinates[0], 0.5f);
  pushFloat(set.coordinates[1], 0.25f);
  pushFloat(set.coordinates[1], 0.5f);
  model.strips.emplace_back();
  model.strips[0].material = 0;
  model.strips[0].commands = {0x98, 0, 3};
  for (std::uint8_t p : {0, 1, 2})
    for (std::uint8_t part : {p, std::uint8_t{0}, std::uint8_t{0}, std::uint8_t{0}, std::uint8_t{0}})
      model.strips[0].commands.insert(model.strips[0].commands.end(), {0, part});
  // Transparent triangle on material 1
  Model::Triangle tri;
  tri.material = 1;
  tri.corners[0] = {{1, 0, 1}, {0, 1, 0}, {255, 255, 255, 128}, {{{0, 0}, {0, 0}}}};
  tri.corners[1] = {{3, 0, 1}, {0, 1, 0}, {255, 255, 255, 128}, {{{1, 0}, {0, 0}}}};
  tri.corners[2] = {{1, 2, 1}, {0, 1, 0}, {255, 255, 255, 128}, {{{0, 1}, {0, 0}}}};
  model.triangles.push_back(tri);
  model.textureNames = {"data\\textures\\red.tgax"};
  model.materials.resize(2);
  model.materials[0].layers.resize(1);
  model.materials[0].layers[0].texture = 0;
  model.materials[1].twoSided = true;
  model.materials[1].blending = MaterialSet::Blending::Transparent;
  model.materials[1].layers.resize(1);
  model.materials[1].layers[0].texture = 0;
  return model;
}

static void TestFixedModelRoundTrip() {
  const Model orig = MakeTestModel();
  const Texture red = SolidColorTexture({220, 40, 20, 255});
  const GltfModel gm{"crate", orig, std::nullopt, {red}};
  const std::vector<std::uint8_t> glb = MakeGltf("crate", {gm}, {{0, kNoChange}});
  CHECK(!glb.empty());

  std::string err;
  const auto loaded = LoadGlbModel(glb, err);
  CHECK(loaded.has_value());
  if (!loaded) {
    std::printf("LoadGlbModel failed: %s\n", err.c_str());
    return;
  }
  CHECK(loaded->model.materials.size() >= 2);
  CHECK(loaded->model.strips.size() >= 1);
  CHECK(loaded->model.triangles.size() == 1);
  CHECK(!loaded->textures.empty());
  if (!loaded->textures.empty() && !loaded->textures[0].pictures.empty()) {
    const auto p = SampleRgba8(loaded->textures[0].pictures[0], 0, 0);
    CHECK(p[0] == 220 && p[1] == 40 && p[2] == 20 && p[3] == 255);
  }
  // Check bounding box covers both opaque (0..2, 0..3, 0) and transparent (1..3, 0..2, 1) triangles
  CHECK(IsNear(loaded->model.low[0], 0.0f) && IsNear(loaded->model.high[0], 3.0f));
  CHECK(IsNear(loaded->model.low[1], 0.0f) && IsNear(loaded->model.high[1], 3.0f));
  CHECK(IsNear(loaded->model.low[2], 0.0f) && IsNear(loaded->model.high[2], 1.0f));
  // Check material flags preserved
  bool foundTwoSidedTransparent = false;
  for (const auto& mat : loaded->model.materials)
    if (mat.twoSided && mat.blending == MaterialSet::Blending::Transparent)
      foundTwoSidedTransparent = true;
  CHECK(foundTwoSidedTransparent);
}

static Character MakeTestCharacter() {
  const float half = std::sqrt(0.5f);
  Character c;
  c.bones.resize(2);
  c.bones[0].nameCrc = 0x11111111;
  c.bones[0].restTurn = {0, 0, 0, 1};
  c.bones[1].nameCrc = 0x22222222;
  c.bones[1].parent = 0;
  c.bones[1].offset = {0, 2, 0};
  c.bones[1].restMove = {0, -2, 0};
  c.bones[1].restTurn = {0, 0, half, half};
  c.vertices.resize(4);
  const std::array<std::array<float, 3>, 4> pts = {{{0, 0, 0}, {1, 0, 0.5f}, {0, 3, -0.5f}, {1, 3, 0}}};
  for (std::size_t i = 0; i < 4; ++i) {
    c.vertices[i].position = pts[i];
    c.vertices[i].normal = {0, 0, 1};
    c.vertices[i].weights = {1, 0, 0};
    c.vertices[i].bones = {static_cast<std::uint16_t>(i / 2), 0, 0};
  }
  c.vertices[3].weights = {0.75f, 0.25f, 0};
  c.vertices[3].bones = {1, 0, 0};
  c.coordinates = {{0.25f, 0.5f}};
  c.textureNames = {"data\\textures\\blue.tgax"};
  c.materials.resize(1);
  c.materials[0].layers.resize(1);
  c.materials[0].layers[0].texture = 0;
  c.pieces = {{0, {0x98, 0, 4, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 2, 0, 2, 0, 0, 0, 3, 0, 3, 0, 0, 0, 0}}};
  return c;
}

static void TestCharacterRoundTripAndBakedTransform() {
  const Character orig = MakeTestCharacter();
  ExpressionTargets origTargets;
  origTargets.targets = {{{0, {0.25f, -0.5f, 0.75f}}, {2, {0.0f, 0.5f, 0.0f}}}};

  const std::vector<std::string> boneNames = {"root", "head"};
  const Texture blue = SolidColorTexture({30, 80, 210, 255});
  const std::vector<std::uint8_t> glb = MakeGltf({"test_char", orig, &origTargets, boneNames, {blue}, {}});
  CHECK(!glb.empty());

  // 1. Direct round-trip of Vexxed Explorer GLB export
  std::string err;
  const auto loaded = LoadGlbCharacter(glb, orig, boneNames, &origTargets, err);
  CHECK(loaded.has_value());
  if (!loaded) {
    std::printf("LoadGlbCharacter failed: %s\n", err.c_str());
    return;
  }
  CHECK(loaded->character.bones.size() == orig.bones.size());
  CHECK(loaded->character.bones[1].offset[1] == 2.0f);
  CHECK(loaded->character.vertices.size() >= 3);
  CHECK(!loaded->textures.empty() && !loaded->textures[0].pictures.empty());
  if (!loaded->textures.empty() && !loaded->textures[0].pictures.empty()) {
    const auto p = SampleRgba8(loaded->textures[0].pictures[0], 1, 1);
    CHECK(p[0] == 30 && p[1] == 80 && p[2] == 210 && p[3] == 255);
  }
  // Check vertex positions match original rest vertices (modulo vertex deduplication order)
  for (const auto& origV : orig.vertices) {
    bool found = false;
    for (const auto& v : loaded->character.vertices) {
      if (IsNear(v.position[0], origV.position[0]) && IsNear(v.position[1], origV.position[1]) &&
          IsNear(v.position[2], origV.position[2])) {
        const float wSum = v.weights[0] + v.weights[1] + v.weights[2];
        CHECK(IsNear(wSum, 1.0f));
        found = true;
        break;
      }
    }
    CHECK(found);
  }
  // Check expression morph targets were imported and map onto valid vertex indices
  CHECK(loaded->targets.has_value());
  if (loaded->targets) {
    CHECK(loaded->targets->targets.size() == 1);
    CHECK(!loaded->targets->targets[0].empty());
    bool foundMove = false;
    for (const auto& m : loaded->targets->targets[0]) {
      CHECK(m.vertex < loaded->character.vertices.size());
      if (IsNear(m.move[0], 0.25f) && IsNear(m.move[1], -0.5f) && IsNear(m.move[2], 0.75f))
        foundMove = true;
    }
    CHECK(foundMove);
    // Verify Face + MoveVertices runs cleanly on the imported character
    Face face(*loaded->targets);
    std::vector<Character::Vertex> moved = loaded->character.vertices;
    std::vector<Matrix> pose(loaded->character.bones.size(), kNoChange);
    MoveVertices(loaded->character, pose, moved, &face);
    CHECK(moved.size() == loaded->character.vertices.size());
  }

  // 2. Simulate a Blender re-export that bakes the 180-degree Y rotation into mesh vertices AND IBMs:
  //    p_glb = (-x, y, -z), IBM_glb = IBM_orig * R_y(180) (column-major: negate columns 0 and 2 of IBM).
  //    Patch the binary chunk of `glb` in-place to verify alignMat restores exact Vexx coordinates!
  std::vector<std::uint8_t> baked = glb;
  const auto readU32 = [&](std::size_t off) {
    return static_cast<std::uint32_t>(baked[off]) | (static_cast<std::uint32_t>(baked[off + 1]) << 8) |
           (static_cast<std::uint32_t>(baked[off + 2]) << 16) | (static_cast<std::uint32_t>(baked[off + 3]) << 24);
  };
  const std::size_t jsonLen = readU32(12);
  const std::string jsonStr(reinterpret_cast<const char*>(baked.data() + 20), jsonLen);
  const std::size_t binStart = 28 + jsonLen;

  // Locate POSITION accessor (accessor 0), morph target POSITION (accessor 4), and inverseBindMatrices (accessor 5)
  auto findAccessorViewOffset = [&](std::size_t accIdx, std::size_t& outCount) -> std::size_t {
    std::size_t at = jsonStr.find("\"accessors\":[");
    for (std::size_t i = 0; i <= accIdx; ++i)
      at = jsonStr.find('{', at + 1);
    const std::size_t bvPos = jsonStr.find("\"bufferView\":", at);
    const std::size_t bv = std::strtoul(jsonStr.c_str() + bvPos + 13, nullptr, 10);
    const std::size_t cntPos = jsonStr.find("\"count\":", at);
    outCount = std::strtoul(jsonStr.c_str() + cntPos + 8, nullptr, 10);
    std::size_t bvat = jsonStr.find("\"bufferViews\":[");
    for (std::size_t i = 0; i <= bv; ++i)
      bvat = jsonStr.find('{', bvat + 1);
    const std::size_t offPos = jsonStr.find("\"byteOffset\":", bvat);
    return binStart + std::strtoul(jsonStr.c_str() + offPos + 13, nullptr, 10);
  };
  auto patchFloat = [&](std::size_t off, float v) {
    const auto bits = std::bit_cast<std::uint32_t>(v);
    baked[off + 0] = static_cast<std::uint8_t>(bits);
    baked[off + 1] = static_cast<std::uint8_t>(bits >> 8);
    baked[off + 2] = static_cast<std::uint8_t>(bits >> 16);
    baked[off + 3] = static_cast<std::uint8_t>(bits >> 24);
  };
  auto getFloat = [&](std::size_t off) { return std::bit_cast<float>(readU32(off)); };

  // Bake 180 deg Y into POSITION (accessor 0): negate X and Z
  std::size_t posCount = 0;
  const std::size_t posOff = findAccessorViewOffset(0, posCount);
  for (std::size_t i = 0; i < posCount; ++i) {
    patchFloat(posOff + i * 12 + 0, -getFloat(posOff + i * 12 + 0));
    patchFloat(posOff + i * 12 + 8, -getFloat(posOff + i * 12 + 8));
  }
  // Bake 180 deg Y into inverseBindMatrices (find the accessor referenced by "inverseBindMatrices":)
  const std::size_t ibmKey = jsonStr.find("\"inverseBindMatrices\":");
  CHECK(ibmKey != std::string::npos);
  if (ibmKey != std::string::npos) {
    const std::size_t ibmAcc = std::strtoul(jsonStr.c_str() + ibmKey + 22, nullptr, 10);
    std::size_t ibmCount = 0;
    const std::size_t ibmOff = findAccessorViewOffset(ibmAcc, ibmCount);
    CHECK(ibmCount == orig.bones.size());
    // Post-multiply each column-major 4x4 IBM by diag(-1, 1, -1, 1): negate columns 0 and 2 (floats 0..3 and 8..11)
    for (std::size_t b = 0; b < ibmCount; ++b) {
      const std::size_t base = ibmOff + b * 64;
      for (std::size_t r = 0; r < 4; ++r) {
        patchFloat(base + (0 * 4 + r) * 4, -getFloat(base + (0 * 4 + r) * 4));
        patchFloat(base + (2 * 4 + r) * 4, -getFloat(base + (2 * 4 + r) * 4));
      }
    }
  }

  const auto bakedLoaded = LoadGlbCharacter(baked, orig, boneNames, &origTargets, err);
  CHECK(bakedLoaded.has_value());
  if (bakedLoaded) {
    for (const auto& origV : orig.vertices) {
      bool found = false;
      for (const auto& v : bakedLoaded->character.vertices) {
        if (IsNear(v.position[0], origV.position[0]) && IsNear(v.position[1], origV.position[1]) &&
            IsNear(v.position[2], origV.position[2])) {
          found = true;
          break;
        }
      }
      CHECK(found);
    }
  }
}

static void TestMalformedInputs() {
  std::string err;
  const std::vector<std::uint8_t> empty;
  CHECK(!LoadGlbModel(empty, err).has_value());

  const std::vector<std::uint8_t> badMagic = {'N', 'O', 'P', 'E', 2, 0, 0, 0, 12, 0, 0, 0};
  CHECK(!LoadGlbModel(badMagic, err).has_value());

  const Character orig = MakeTestCharacter();
  CHECK(!LoadGlbCharacter(badMagic, orig, {"root", "head"}, nullptr, err).has_value());
}

int main() {
  TestTextureTilingAndDownsample();
  TestFindModOverride();
  TestFixedModelRoundTrip();
  TestCharacterRoundTripAndBakedTransform();
  TestMalformedInputs();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
