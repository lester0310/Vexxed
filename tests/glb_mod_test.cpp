// Tests for the models (.glb) and pictures (.png) of mods.
#include "animation/face.hpp"
#include "animation/pose.hpp"
#include "files/character.hpp"
#include "files/game_files.hpp"
#include "files/model.hpp"
#include "files/texture.hpp"
#include "files/tree_archive.hpp"
#include "mods/glb_files.hpp"
#include "mods/glb_parse.hpp"
#include "mods/picture_file.hpp"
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

constexpr char kName[] = "data\\actors\\test_char.atf";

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
  const Texture tex = PictureFile{4, 4, rgba}.ToTexture();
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
  const Texture npotTex = PictureFile{6, 4, npot}.ToTexture();
  CHECK(npotTex.width == 6 && npotTex.height == 4 && npotTex.levels == 1);

  // Oversized texture (>1024) downsamples to fit GX's 10-bit size fields
  std::vector<std::uint8_t> big(2048 * 512 * 4, 0xCC);
  const Texture down = PictureFile{2048, 512, big}.ToTexture();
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
  CHECK(!PictureFile::Read(badPng, err).has_value());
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

  // A file in the game's own format wins over a .glb of a mod with less priority, and the other way round.
  {
    std::ofstream(modB / "data/actors/jinx/jinx_model.atf", std::ios::binary) << "B";
  }
  fs::rename(modB / "data/actors/jinx/jinx_model.glb", modB / "data/actors/jinx/other.glb");
  files.AddModFolder(modB);
  CHECK(!FindModOverride(files, "data\\actors\\jinx\\jinx_model.atf", ".glb").has_value());
  fs::rename(modB / "data/actors/jinx/other.glb", modB / "data/actors/jinx/jinx_model.glb");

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

// The commands name the format of the points. With another one, the chip reads the places in the pictures wrong.
static bool HasRightCommands(const Model& model) {
  return std::all_of(model.strips.begin(), model.strips.end(), [&](const Model::Strips& strips) {
    const std::size_t count = model.vertices[strips.vertices].Count();
    const std::array<std::size_t, 5> limits = {count, count, count, count, count};
    return CheckStrips(strips.commands, Model::kVertexFormat, limits.data(), limits.size());
  });
}
static bool HasRightCommands(const Character& character) {
  const std::array<std::size_t, 3> limits = {character.vertices.size(), character.vertices.size(), character.coordinates.size()};
  return std::all_of(character.pieces.begin(), character.pieces.end(),
                     [&](const auto& piece) { return CheckStrips(piece.commands, Character::kVertexFormat, limits.data(), limits.size()); });
}

static void TestFixedModelRoundTrip() {
  const Model orig = MakeTestModel();
  const Texture red = SolidColorTexture({220, 40, 20, 255});
  const GltfModel gm{"crate", orig, std::nullopt, {red}};
  const std::vector<std::uint8_t> glb = MakeGltf("crate", {gm}, {{0, kNoChange}});
  CHECK(!glb.empty());

  std::string err;
  const auto loaded = LoadGlbModel(glb, orig, "data\\crate.mtf", {}, err);
  CHECK(loaded && !loaded->model.strips.empty() && HasRightCommands(loaded->model));
  // An object without a model of its own gets one, with the box of what it shows.
  const auto added = LoadGlbModel(glb, Model{}, "data\\shards.atr", {}, err);
  CHECK(added && !added->model.strips.empty() && HasRightCommands(added->model) && IsNear(added->model.high[1], loaded->model.high[1]));
  Model large = orig; // the file of the game can name a larger box than it shows
  large.low[1] -= 50;
  const auto inLarge = LoadGlbModel(glb, large, "data\\crate.mtf", {}, err);
  CHECK(loaded && inLarge && IsNear(inLarge->model.low[1], loaded->model.low[1] - 50) && IsNear(inLarge->model.high[1], loaded->model.high[1]));
  CHECK(loaded.has_value());
  if (!loaded) {
    std::printf("LoadGlbModel failed: %s\n", err.c_str());
    return;
  }
  CHECK(loaded->model.materials.size() >= 2);
  CHECK(loaded->model.strips.size() >= 1);
  CHECK(loaded->model.triangles.size() == 1);
  CHECK(!loaded->textures.empty());
  if (!loaded->textures.empty() && loaded->textures[0] && !loaded->textures[0]->pictures.empty()) {
    const auto p = SampleRgba8(loaded->textures[0]->pictures[0], 0, 0);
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

  const std::vector<std::string> boneNames = NameBones(kName, 2);
  const Texture blue = SolidColorTexture({30, 80, 210, 255});
  const std::vector<std::uint8_t> glb = MakeGltf({"test_char", orig, &origTargets, boneNames, {blue}, {}});
  CHECK(!glb.empty());

  // 1. Direct round-trip of Vexxed Explorer GLB export
  std::string err;
  const auto loaded = LoadGlbCharacter(glb, orig, &origTargets, kName, {}, err);
  CHECK(loaded && !loaded->character.pieces.empty() && HasRightCommands(loaded->character));
  CHECK(loaded.has_value());
  if (!loaded) {
    std::printf("LoadGlbCharacter failed: %s\n", err.c_str());
    return;
  }
  CHECK(loaded->character.bones.size() == orig.bones.size());
  CHECK(loaded->character.bones[1].offset[1] == 2.0f);
  CHECK(loaded->character.vertices.size() >= 3);
  CHECK(!loaded->textures.empty() && loaded->textures[0] && !loaded->textures[0]->pictures.empty());
  if (!loaded->textures.empty() && loaded->textures[0] && !loaded->textures[0]->pictures.empty()) {
    const auto p = SampleRgba8(loaded->textures[0]->pictures[0], 1, 1);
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

  const auto bakedLoaded = LoadGlbCharacter(baked, orig, &origTargets, kName, {}, err);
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

// Changes a .glb file as another program would.
struct Edit {
  glb::Json json;
  std::vector<std::uint8_t> data;

  explicit Edit(const std::vector<std::uint8_t>& file) {
    std::string error;
    const auto document = glb::Document::Parse(file, error);
    CHECK(document.has_value());
    if (document) {
      json = document->json;
      data.assign(document->data.begin(), document->data.end());
    }
  }
  std::size_t AddView(const std::vector<std::uint8_t>& bytes) {
    json["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", data.size()}, {"byteLength", bytes.size()}});
    data.insert(data.end(), bytes.begin(), bytes.end());
    data.resize((data.size() + 3) & ~std::size_t{3});
    return json["bufferViews"].size() - 1;
  }
  std::size_t AddFloats(const std::vector<float>& values) {
    std::vector<std::uint8_t> bytes(values.size() * 4);
    std::memcpy(bytes.data(), values.data(), bytes.size());
    return AddView(bytes);
  }
  std::vector<float> ReadFloats(std::size_t accessor, std::size_t parts) const {
    return glb::Document{json, data}.ReadFloats(accessor, parts).value_or(std::vector<float>());
  }
  std::vector<std::uint8_t> Save() const {
    std::string text = json.dump();
    text.resize((text.size() + 3) & ~std::size_t{3}, ' ');
    std::vector<std::uint8_t> out = {'g', 'l', 'T', 'F', 2, 0, 0, 0};
    const auto put = [&](std::size_t value) {
      for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    put(28 + text.size() + data.size());
    put(text.size());
    put(0x4E4F534A);
    out.insert(out.end(), text.begin(), text.end());
    put(data.size());
    put(0x004E4942);
    out.insert(out.end(), data.begin(), data.end());
    return out;
  }
};

static bool HasPoint(const Character& character, const std::array<float, 3>& at) {
  return std::any_of(character.vertices.begin(), character.vertices.end(), [&](const auto& vertex) {
    return IsNear(vertex.position[0], at[0], 1e-3f) && IsNear(vertex.position[1], at[1], 1e-3f) && IsNear(vertex.position[2], at[2], 1e-3f);
  });
}
static bool HasPoints(const Character& character, const Character& original) {
  return std::all_of(original.vertices.begin(), original.vertices.end(), [&](const auto& vertex) { return HasPoint(character, vertex.position); });
}

// Four bones that do not lie on one line, so that their places tell how the character has been turned.
static Character MakeFourBones() {
  Character c = MakeTestCharacter();
  c.bones.resize(4);
  c.bones[2].nameCrc = 3;
  c.bones[2].parent = 0;
  c.bones[2].offset = {1, 1, 0};
  c.bones[2].restMove = {-1, -1, 0};
  c.bones[2].restTurn = {0, 0, 0, 1};
  c.bones[3].nameCrc = 4;
  c.bones[3].parent = 0;
  c.bones[3].offset = {0, 1, 2};
  c.bones[3].restMove = {0, -1, -2};
  c.bones[3].restTurn = {0, 0, 0, 1};
  return c;
}

static std::vector<std::uint8_t> Save(const Character& character, const ExpressionTargets* targets = nullptr) {
  return MakeGltf({"test_char", character, targets, NameBones(kName, character.bones.size()), {SolidColorTexture({30, 80, 210, 255})}, {}});
}

static void TestBlenderShapeKeys() {
  const Character original = MakeTestCharacter();
  ExpressionTargets targets;
  targets.targets = {{{0, {0.25f, -0.5f, 0.75f}}}, {{2, {0, 0.5f, 0}}}};
  Edit edit(Save(original, &targets));
  // Blender stores only the points that move, and no list for the others.
  for (auto& target : edit.json["meshes"][0]["primitives"][0]["targets"]) {
    const std::size_t number = target["POSITION"];
    const auto values = edit.ReadFloats(number, 3);
    for (std::size_t i = 0; i < values.size() / 3; ++i)
      if (values[i * 3] != 0 || values[i * 3 + 1] != 0 || values[i * 3 + 2] != 0) {
        const auto places = edit.AddView({static_cast<std::uint8_t>(i), 0});
        const auto moves = edit.AddFloats({values[i * 3], values[i * 3 + 1], values[i * 3 + 2]});
        auto& accessor = edit.json["accessors"][number];
        accessor.erase("bufferView");
        accessor["sparse"] = {{"count", 1}, {"indices", {{"bufferView", places}, {"componentType", 5123}}}, {"values", {{"bufferView", moves}}}};
      }
  }
  // The names tell which one is which.
  auto& mesh = edit.json["meshes"][0];
  std::swap(mesh["extras"]["targetNames"][0], mesh["extras"]["targetNames"][1]);
  std::swap(mesh["primitives"][0]["targets"][0], mesh["primitives"][0]["targets"][1]);
  std::string error;
  const auto loaded = LoadGlbCharacter(edit.Save(), original, &targets, kName, {}, error);
  CHECK(loaded && loaded->targets && loaded->targets->targets.size() == 2);
  if (loaded && loaded->targets && loaded->targets->targets.size() == 2) {
    CHECK(loaded->report.warnings.empty());
    CHECK(loaded->targets->targets[0].size() == 1 && loaded->targets->targets[0][0].move == (Vector{0.25f, -0.5f, 0.75f}));
    CHECK(loaded->targets->targets[1].size() == 1 && loaded->targets->targets[1][0].move == (Vector{0, 0.5f, 0}));
  }
  // Without a face in the game, they are of no use.
  const auto still = LoadGlbCharacter(edit.Save(), original, nullptr, kName, {}, error);
  CHECK(still && !still->targets && still->report.warnings.size() == 1);
}

static void TestTurnedBones() {
  const Character original = MakeFourBones();
  Edit edit(Save(original));
  // Another program gives each bone other axes, makes the character twice as large, and turns it by a quarter.
  const std::size_t accessor = edit.json["skins"][0]["inverseBindMatrices"], points = edit.json["meshes"][0]["primitives"][0]["attributes"]["POSITION"];
  const glb::Mat4 larger = {0, 0, -2, 0, 0, 2, 0, 0, 2, 0, 0, 0, 5, 0, 0, 1};
  const glb::Mat4 turns[] = {{0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1},
                             {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1}, {-1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
  const auto matrices = edit.ReadFloats(accessor, 16);
  std::vector<float> changed;
  CHECK(matrices.size() == 64);
  for (std::size_t i = 0; i < 4 && matrices.size() == 64; ++i) {
    glb::Mat4 matrix;
    std::copy_n(matrices.begin() + static_cast<std::ptrdiff_t>(i * 16), 16, matrix.begin());
    matrix = glb::Multiply(turns[i], glb::Multiply(matrix, *glb::Invert(larger)));
    changed.insert(changed.end(), matrix.begin(), matrix.end());
  }
  edit.json["accessors"][accessor]["bufferView"] = edit.AddFloats(changed);
  auto positions = edit.ReadFloats(points, 3);
  for (std::size_t i = 0; i < positions.size(); i += 3) {
    const Vector moved = glb::MovePoint(larger, {positions[i], positions[i + 1], positions[i + 2]});
    std::copy(moved.begin(), moved.end(), positions.begin() + static_cast<std::ptrdiff_t>(i));
  }
  edit.json["accessors"][points]["bufferView"] = edit.AddFloats(positions);
  std::string error;
  const auto loaded = LoadGlbCharacter(edit.Save(), original, nullptr, kName, {}, error);
  CHECK(loaded && HasPoints(loaded->character, original));
}

// The bone that turns the normal of a point is not always the strongest one, and glTF does not tell it.
static void TestNormalBones() {
  Character original = MakeFourBones();
  auto& vertex = original.vertices[0];
  vertex.bones = {0, 1, 0};
  vertex.weights = {0.75f, 0.25f, 0};
  vertex.normalBone = 1;
  std::string error;
  const auto loaded = LoadGlbCharacter(Save(original), original, nullptr, kName, {}, error);
  CHECK(loaded.has_value());
  std::size_t found = 0;
  for (std::size_t i = 0; loaded && i < loaded->character.vertices.size(); ++i) {
    const auto& one = loaded->character.vertices[i];
    if (IsNear(one.position[0], vertex.position[0]) && IsNear(one.position[1], vertex.position[1]) && IsNear(one.position[2], vertex.position[2])) {
      CHECK(one.normalBone == 1 && one.bones[0] == 0);
      ++found;
    }
  }
  CHECK(found > 0);
}

static void TestOtherBones() {
  const Character original = MakeFourBones();
  std::string error;
  // A bone that the game does not have moves with the one above it.
  Edit edit(Save(original));
  auto& nodes = edit.json["nodes"];
  const std::size_t second = edit.json["skins"][0]["joints"][1];
  nodes[second]["name"] = "ponytail";
  auto loaded = LoadGlbCharacter(edit.Save(), original, nullptr, kName, {}, error);
  CHECK(loaded && HasPoints(loaded->character, original) && loaded->report.warnings.size() == 1);
  CHECK(loaded && loaded->report.warnings[0].find("ponytail") != std::string::npos);
  CHECK(loaded && std::all_of(loaded->character.vertices.begin(), loaded->character.vertices.end(), [](const auto& vertex) { return vertex.bones[0] == 0; }));

  // Blender adds a number to a name that exists twice.
  nodes[second]["name"] = "bone_01.001";
  loaded = LoadGlbCharacter(edit.Save(), original, nullptr, kName, {}, error);
  CHECK(loaded && loaded->report.warnings.empty());

  // A mesh without a skin that hangs on a bone follows it, and lies where the file shows it. Others are left out.
  const std::size_t hat = nodes.size();
  nodes.push_back({{"name", "hat"}, {"mesh", edit.json["meshes"].size()}, {"translation", {0, 1, 0}}});
  nodes.push_back({{"name", "lamp"}, {"mesh", edit.json["meshes"].size()}});
  nodes[second]["children"] = {hat};
  edit.json["scenes"][0]["nodes"].push_back(hat + 1);
  const std::size_t view = edit.AddFloats({0, 0, 0, 1, 0, 0, 0, 1, 0});
  edit.json["accessors"].push_back({{"bufferView", view}, {"componentType", 5126}, {"count", 3}, {"type", "VEC3"}});
  edit.json["meshes"].push_back({{"primitives", {{{"attributes", {{"POSITION", edit.json["accessors"].size() - 1}}}}}}});
  loaded = LoadGlbCharacter(edit.Save(), original, nullptr, kName, {}, error);
  CHECK(loaded && loaded->character.vertices.size() == 4 + 3 && loaded->character.pieces.size() == 2);
  if (loaded && loaded->character.vertices.size() == 7) {
    const auto& tip = loaded->character.vertices[4]; // one step up from the second bone, whose axes are turned by a quarter
    CHECK(IsNear(vector_math::Length(vector_math::operator-(tip.position, Vector{0, 2, 0})), 1.0f) && tip.bones[0] == 1 && IsNear(tip.position[2], 0));
    CHECK(loaded->report.warnings.size() == 1 && loaded->report.warnings[0].find("lamp") != std::string::npos);
  }

  // Another skeleton does not fit.
  for (const auto& joint : edit.json["skins"][0]["joints"])
    nodes[joint.get<std::size_t>()]["name"] = "mixamorig";
  edit.json["skins"][0]["joints"].erase(3);
  CHECK(!LoadGlbCharacter(edit.Save(), original, nullptr, kName, {}, error) && error.find("no bone") != std::string::npos);
}

// The game's crate with a reflection, light on the second set of coordinates, and movement
static Model MakeRichModel() {
  Model model = MakeTestModel();
  model.textureNames.push_back("data\\textures\\light.tgax");
  model.textureNames.push_back("data\\textures\\shine.tgax");
  auto& layers = model.materials[0].layers;
  layers[0].motion = MaterialSet::Layer::Motion::Forward;
  layers.resize(3);
  layers[1].kind = MaterialSet::Layer::kLight;
  layers[1].texture = 1;
  layers[1].coordinates = 1;
  layers[2].kind = MaterialSet::Layer::kReflection;
  layers[2].texture = 2;
  model.low = {0, 0, 0};
  model.high = {3, 3, 1};
  return model;
}

static void TestMaterialsStay() {
  const Model original = MakeRichModel();
  const Texture red = SolidColorTexture({220, 40, 20, 255}), white = SolidColorTexture({255, 255, 255, 255});
  const GlbPictures disc{{}, [&](const std::string& name) { return std::optional(name.ends_with("red.tgax") ? red : white); }};
  const std::vector<std::uint8_t> file = MakeGltf("crate", {GltfModel{"crate", original, std::nullopt, {red, white, white}}}, {{0, kNoChange}});
  const std::string name = "data\\models\\crate.mtf";
  std::string error;

  // As Blender saves it: without the layers, with the materials in another order, and a number after a name
  Edit edit(file);
  auto& materials = edit.json["materials"];
  edit.json["asset"]["generator"] = "Khronos glTF Blender I/O";
  for (auto& material : materials)
    material.erase("extras");
  std::swap(materials[0], materials[1]);
  materials[1]["name"] = "crate_0.001";
  for (auto& primitive : edit.json["meshes"][0]["primitives"]) {
    primitive["material"] = 1 - primitive["material"].get<int>();
    primitive["attributes"].erase("COLOR_0");
  }
  auto loaded = LoadGlbModel(edit.Save(), original, name, disc, error);
  CHECK(loaded.has_value());
  if (loaded) {
    const Model& model = loaded->model;
    CHECK(loaded->report.warnings.empty() && loaded->report.newPictures == 0 && loaded->report.keptMaterials == 2 && loaded->report.newMaterials == 0);
    CHECK(model.materials.size() == 2 && model.materials[0].layers.size() == 3 && model.materials[0].layers[0].motion == MaterialSet::Layer::Motion::Forward);
    CHECK(model.textureNames.size() == 3 && model.textureNames[0] == original.textureNames[0] && !loaded->textures[0]); // read from the disc
    CHECK(model.strips.size() == 1 && model.strips[0].material == 0);
    CHECK(model.triangles.size() == 1 && model.triangles[0].corners[0].color == (std::array<std::uint8_t, 4>{255, 255, 255, 128})); // the game's opacity
    CHECK(model.vertices[0].colors[0] == 200 && model.vertices[0].colors[3] == 255);
  }

  // A name of a character's material means nothing here.
  Edit other(file);
  other.json["materials"][0]["name"] = "material_0";
  loaded = LoadGlbModel(other.Save(), original, name, disc, error);
  CHECK(loaded && loaded->report.keptMaterials == 1 && loaded->report.newMaterials == 1);

  // A new colour changes only the picture.
  materials[1]["pbrMetallicRoughness"]["baseColorFactor"] = {1, 1, 0.2158605f, 1}; // half as bright as a picture with 128 shows
  loaded = LoadGlbModel(edit.Save(), original, name, disc, error);
  CHECK(loaded && loaded->report.newPictures == 1 && loaded->model.materials[0].layers.size() == 3);
  if (loaded && loaded->report.newPictures == 1) {
    const auto number = static_cast<std::size_t>(loaded->model.materials[0].layers[0].texture);
    CHECK(loaded->textures[number] && SampleRgba8(loaded->textures[number]->pictures[0], 0, 0)[0] == 220);
    CHECK(loaded->textures[number] && SampleRgba8(loaded->textures[number]->pictures[0], 0, 0)[2] < 12);
    CHECK(!loaded->textures[static_cast<std::size_t>(loaded->model.materials[1].layers[0].texture)]); // the other one still has the old picture
  }

  // The opacity of a solid picture tells where it shines. A picture without any keeps that of the game.
  const GlbPictures shiny{{}, [&](const std::string&) { return std::optional(SolidColorTexture({1, 2, 3, 77})); }};
  loaded = LoadGlbModel(edit.Save(), original, name, shiny, error);
  CHECK(loaded.has_value());
  if (loaded) {
    const auto opacity = [&](std::size_t material) {
      const auto& picture = loaded->textures[static_cast<std::size_t>(loaded->model.materials[material].layers[0].texture)];
      return picture ? SampleRgba8(picture->pictures[0], 0, 0)[3] : 0;
    };
    CHECK(opacity(0) == 77 && opacity(1) == 255); // the second one is really clear, so its opacity is seen
  }

  // Without the second UV map there is no baked light.
  for (auto& primitive : edit.json["meshes"][0]["primitives"])
    primitive["attributes"].erase("TEXCOORD_1");
  loaded = LoadGlbModel(edit.Save(), original, name, disc, error);
  CHECK(loaded && loaded->model.materials[0].layers.size() == 2 && loaded->report.warnings.size() == 1);

  // A custom property names a picture to reflect: of the file, with or without its ending. Only that material gets it.
  Edit marked = edit;
  const std::size_t added = marked.json["images"].size();
  marked.json["images"].push_back(marked.json["images"][0]);
  marked.json["images"][added]["name"] = "sky";
  marked.json["materials"][1]["extras"] = {{"vexxed_reflection", "sky.png"}};
  loaded = LoadGlbModel(marked.Save(), original, name, disc, error);
  CHECK(loaded.has_value());
  if (loaded) {
    const auto& layers = loaded->model.materials[0].layers;
    CHECK(layers.size() == 2 && layers.back().kind == MaterialSet::Layer::kReflection && loaded->textures[static_cast<std::size_t>(layers.back().texture)]);
    CHECK(loaded->model.materials[1].layers.size() == 1);
  }

  // A picture that is nowhere is said.
  marked.json["materials"][1]["extras"] = {{"vexxed_reflection", "nowhere.png"}};
  loaded = LoadGlbModel(marked.Save(), original, name, disc, error);
  CHECK(loaded && loaded->model.materials[0].layers.size() == 2 && loaded->report.warnings.size() == 2);

  // A picture that cannot be read: the game's own stays.
  materials[1]["pbrMetallicRoughness"].erase("baseColorFactor");
  const std::size_t image = edit.json["textures"][materials[1]["pbrMetallicRoughness"]["baseColorTexture"]["index"].get<std::size_t>()]["source"];
  edit.json["images"][image] = {{"name", "broken"}, {"uri", "../secret.png"}};
  loaded = LoadGlbModel(edit.Save(), original, name, disc, error);
  CHECK(loaded && loaded->report.newPictures == 0 && loaded->report.warnings.size() == 2 && loaded->model.textureNames[0] == original.textureNames[0]);

  // A shape without a material is white, and a new material has its own colour.
  edit.json["meshes"][0]["primitives"][0].erase("material");
  materials[0] = {{"name", "paint"}, {"pbrMetallicRoughness", {{"baseColorFactor", {0, 1, 0, 1}}}}};
  edit.json["meshes"][0]["primitives"][1]["material"] = 0;
  loaded = LoadGlbModel(edit.Save(), original, name, disc, error);
  CHECK(loaded && loaded->report.newMaterials == 2 && loaded->report.keptMaterials == 0 && loaded->report.newPictures == 2 && loaded->model.materials.size() == 4);
}

static void TestInstall() {
  const fs::path temp = fs::temp_directory_path() / "vexxed_glb_install_test";
  std::error_code problem;
  fs::remove_all(temp, problem);
  fs::create_directories(temp);
  CHECK(CanReplace("DATA/a/b.ATF") && CanReplace("data\\a.mtf") && !CanReplace("data\\a.tgax"));
  CHECK(PlaceInMod(temp, "data\\models\\crate.mtf") == temp / "data/models/crate.glb");
  CHECK(!PlaceInMod(temp, "data\\..\\..\\crate.mtf") && !PlaceInMod(temp, "data\\a.tgax"));

  // Not a model, and not on the disc: nothing is written.
  const auto archiveData = MakeArchive("data\\models\\crate.mtf", "orig");
  std::string error;
  auto archive = TreeArchive::Open(
      [&](std::uint32_t at, void* out, std::uint32_t size) {
        if (at + size > archiveData.size())
          return false;
        std::copy_n(archiveData.data() + at, size, static_cast<std::uint8_t*>(out));
        return true;
      },
      static_cast<std::uint32_t>(archiveData.size()), error);
  GameFiles files(std::move(*archive));
  CHECK(!InstallGlb(files, temp / "missing.glb", "data\\models\\crate.mtf", temp / "mod", error) && !error.empty());
  { std::ofstream(temp / "bad.glb") << "no"; }
  CHECK(!InstallGlb(files, temp / "bad.glb", "data\\models\\crate.mtf", temp / "mod", error) && !fs::exists(temp / "mod"));
  fs::remove_all(temp, problem);
}

// Whatever a file holds, it is refused or read, and never harms the game.
static void TestDamagedFiles() {
  const Character original = MakeTestCharacter();
  ExpressionTargets targets;
  targets.targets = {{{0, {0.25f, -0.5f, 0.75f}}}};
  const std::vector<std::uint8_t> file = Save(original, &targets);
  std::string error;
  for (std::size_t size = 0; size < file.size(); size += 7)
    CHECK(!LoadGlbCharacter(std::span(file).first(size), original, &targets, kName, {}, error));
  std::uint32_t random = 1;
  for (int round = 0; round < 3000; ++round) {
    std::vector<std::uint8_t> bad = file;
    for (int i = 0; i < 3; ++i) {
      random = random * 1664525 + 1013904223;
      const std::uint32_t at = 20 + (random >> 8) % (static_cast<std::uint32_t>(file.size()) - 20);
      bad[at] = static_cast<std::uint8_t>(i == 0 ? '0' + random % 10 : random >> 3);
    }
    const auto loaded = LoadGlbCharacter(bad, original, &targets, kName, {}, error);
    if (!loaded)
      continue;
    for (const Character::Piece& piece : loaded->character.pieces) {
      const std::size_t limits[] = {loaded->character.vertices.size(), loaded->character.vertices.size(), loaded->character.coordinates.size()};
      CHECK(CheckStrips(piece.commands, Character::kVertexFormat, limits, 3) && piece.material < loaded->character.materials.size());
    }
    for (const auto& vertex : loaded->character.vertices)
      CHECK(vertex.bones[0] < 2 && vertex.bones[1] < 2 && vertex.bones[2] < 2);
  }
  // A list without data can name any size.
  Edit edit(file);
  edit.json["accessors"][0].erase("bufferView");
  edit.json["accessors"][0]["count"] = 4000000000u;
  CHECK(!LoadGlbCharacter(edit.Save(), original, &targets, kName, {}, error));
  Edit packed(file);
  packed.json["extensionsRequired"] = {"KHR_draco_mesh_compression"};
  CHECK(!LoadGlbCharacter(packed.Save(), original, &targets, kName, {}, error) && error.find("Compression") != std::string::npos);
  const std::string text = "{\"asset\":{\"version\":\"2.0\"}, \"meshes\":[]}";
  CHECK(!LoadGlbCharacter(std::vector<std::uint8_t>(text.begin(), text.end()), original, &targets, kName, {}, error) && error.find(".gltf") != std::string::npos);
}

static void TestMalformedInputs() {
  std::string err;
  const std::vector<std::uint8_t> empty;
  CHECK(!LoadGlbModel(empty, MakeTestModel(), "a.mtf", {}, err).has_value());

  const std::vector<std::uint8_t> badMagic = {'N', 'O', 'P', 'E', 2, 0, 0, 0, 12, 0, 0, 0};
  CHECK(!LoadGlbModel(badMagic, MakeTestModel(), "a.mtf", {}, err).has_value());

  const Character orig = MakeTestCharacter();
  CHECK(!LoadGlbCharacter(badMagic, orig, nullptr, kName, {}, err).has_value());
}

int main() {
  TestTextureTilingAndDownsample();
  TestFindModOverride();
  TestFixedModelRoundTrip();
  TestCharacterRoundTripAndBakedTransform();
  TestMalformedInputs();
  TestBlenderShapeKeys();
  TestTurnedBones();
  TestNormalBones();
  TestOtherBones();
  TestMaterialsStay();
  TestInstall();
  TestDamagedFiles();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
