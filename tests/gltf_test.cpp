// Tests of the glTF writer with a character made here, so that no game file is needed.
#include "animation/pose.hpp"
#include "files/part_file.hpp"
#include "files/tree_archive.hpp"
#include "tools/gltf.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

using Bytes = std::vector<std::uint8_t>;

static std::uint32_t Little(const Bytes& data, std::size_t at) {
  return at + 4 <= data.size() ? data[at] | data[at + 1] << 8 | data[at + 2] << 16 | static_cast<std::uint32_t>(data[at + 3]) << 24 : 0;
}
static bool IsNear(float a, float b) { return std::fabs(a - b) < 1e-5f; }

struct Glb {
  std::string json;
  Bytes data;

  explicit Glb(const Bytes& file) {
    const std::size_t size = Little(file, 12);
    CHECK(Little(file, 0) == 0x46546C67 && Little(file, 4) == 2 && Little(file, 8) == file.size());
    CHECK(size % 4 == 0 && Little(file, 16) == 0x4E4F534A && Little(file, 24 + size) == 0x004E4942);
    json.assign(file.begin() + 20, file.begin() + 20 + static_cast<std::ptrdiff_t>(size));
    data.assign(file.begin() + 28 + static_cast<std::ptrdiff_t>(size), file.end());
    CHECK(Little(file, 20 + size) == data.size());
  }
  bool Has(const std::string& text) const { return json.find(text) != std::string::npos; }
  // The number after `key`, looked for from `from` on
  std::size_t After(const std::string& key, std::size_t from = 0) const {
    const std::size_t at = json.find(key, from);
    CHECK(at != std::string::npos);
    return at == std::string::npos ? 0 : std::strtoul(json.c_str() + at + key.size(), nullptr, 10);
  }
  // The start of the object with this number in a list of objects without inner objects
  std::size_t Item(const std::string& list, std::size_t number) const {
    std::size_t at = json.find("\"" + list + "\":[");
    for (std::size_t i = 0; i <= number && at != std::string::npos; ++i)
      at = json.find('{', at + 1);
    return at;
  }
  std::size_t Start(std::size_t accessor) const { return After("\"byteOffset\":", Item("bufferViews", After("\"bufferView\":", Item("accessors", accessor)))); }
  std::size_t Count(std::size_t accessor) const { return After("\"count\":", Item("accessors", accessor)); }
  std::uint32_t Whole(std::size_t accessor, std::size_t i) const { return Little(data, Start(accessor) + 4 * i); }
  float Float(std::size_t accessor, std::size_t i) const { return std::bit_cast<float>(Whole(accessor, i)); }
};

static Character MakeCharacter() {
  const float half = std::sqrt(0.5f);
  Character character;
  character.bones.resize(2);
  character.bones[0].restTurn = {0, 0, 0, 1};
  character.bones[1].parent = 0;
  character.bones[1].offset = {0, 2, 0};
  character.bones[1].restMove = {0, -2, 0};
  character.bones[1].restTurn = {0, 0, half, half}; // a quarter around z
  character.vertices.resize(4);
  const std::array<std::array<float, 3>, 4> places = {{{0, 0, 0}, {1, 0, 0}, {0, 3, 0}, {1, 3, 0}}};
  for (std::size_t i = 0; i < 4; ++i) {
    character.vertices[i].position = places[i];
    character.vertices[i].normal = {0, 0, 1};
    character.vertices[i].weights = {1, 0, 0};
    character.vertices[i].bones = {static_cast<std::uint16_t>(i / 2), 0, 0};
  }
  character.vertices[3].weights = {0.75f, 0.25f, 0};
  character.coordinates = {{0.25f, 0.5f}};
  character.textureNames = {"data\\textures\\red.tgax", "data\\textures\\missing.tgax"};
  character.materials.resize(2);
  character.materials[0].layers.resize(1);
  character.materials[0].layers[0].texture = 0;
  character.materials[1].twoSided = true;
  character.materials[1].blending = Character::Blending::Holes;
  character.materials[1].layers.resize(1);
  character.materials[1].layers[0].texture = 1;
  // A strip of four corners, then the same as a strip whose first triangle has no surface
  character.pieces = {{0, {0x98, 0, 4, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 2, 0, 2, 0, 0, 0, 3, 0, 3, 0, 0, 0, 0}},
                      {1, {0x98, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 2, 0, 2, 0, 0}}};
  return character;
}

// A level with one fixed model in two places: a triangle in strips and another one that is stored by itself
static void TestLevel() {
  const auto number = [](Bytes& out, float value) {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (int shift = 24; shift >= 0; shift -= 8)
      out.push_back(static_cast<std::uint8_t>(bits >> shift));
  };
  Model model;
  Model::Vertices& set = model.vertices.emplace_back();
  for (const float value : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f, 0.0f})
    number(set.positions, value);
  set.normals = {0, 0, 64};
  set.colors = {10, 20, 30, 40};
  set.shortCoordinates[1] = true;
  number(set.coordinates[0], 0.25f);
  number(set.coordinates[0], 0.5f);
  set.coordinates[1] = {2, 0, 0xFF, 0}; // 1 and -0.5
  model.strips.emplace_back();
  model.strips[0].commands = {0x98, 0, 3};
  for (const std::uint8_t position : {0, 1, 2})
    for (const std::uint8_t part : {position, std::uint8_t{0}, std::uint8_t{0}, std::uint8_t{0}, std::uint8_t{0}})
      model.strips[0].commands.insert(model.strips[0].commands.end(), {0, part});
  model.triangles.emplace_back();
  model.triangles[0].corners[2].position = {7, 8, 9};
  model.textureNames = {"data\\textures\\missing.tgax"};
  model.materials.resize(1);
  model.materials[0].layers.resize(1);
  model.materials[0].layers[0].kind = MaterialSet::Layer::kLight;
  model.materials[0].layers[0].texture = 0;
  model.materials[0].layers[0].coordinates = 1;
  Matrix moved = kNoChange;
  moved[0][3] = 5;
  const Glb file(MakeGltf("level", {{"wall", std::move(model), {}, {std::nullopt}}}, {{0, kNoChange}, {0, moved}}));
  CHECK(file.Has("\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]") && file.Has("\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,5,0,0,1]"));
  CHECK(file.Has("\"children\":[0,1]") && file.Has("\"scenes\":[{\"nodes\":[2]}]"));
  const std::size_t positions = file.After("\"POSITION\":"), second = file.After("\"TEXCOORD_1\":"), indices = file.After("\"indices\":");
  CHECK(file.Count(positions) == 6 && file.Count(indices) == 6 && file.Float(positions, 15) == 7 && file.Float(positions, 17) == 9);
  CHECK(file.Float(second, 0) == 1 && file.Float(second, 1) == -0.5f && file.Float(file.After("\"TEXCOORD_0\":"), 1) == 0.5f);
  CHECK(file.Float(file.After("\"NORMAL\":"), 2) == 1 && file.Whole(file.After("\"COLOR_0\":"), 0) == 0x281E140A);
  CHECK(file.Has("\"extras\":{\"layers\":[[3,-1,1,1,1,1]]}")); // the picture could not be read
}

int main() {
  TestLevel();
  const Character character = MakeCharacter();
  Texture red;
  red.width = red.height = 4;
  for (int i = 0; i < 16; ++i)
    red.pixels.insert(red.pixels.end(), {255, 200}); // opacity, red
  for (int i = 0; i < 16; ++i)
    red.pixels.insert(red.pixels.end(), {30, 10}); // green, blue
  Animation animation;
  animation.bones = 2;
  animation.frames = 2;
  animation.framesPerSecond = 30;
  animation.keys.resize(4);
  animation.keys[0].move = {0, 1, 0};
  animation.keys[2].move = {5, 1, 0};
  animation.keys[1].turn = {0, 0, 0.6f, 0.8f};
  animation.keys[3].turn = {0, 0, -0.6f, -0.8f}; // the same turn, with the opposite numbers
  ExpressionTargets targets;
  targets.targets = {{{2, {0, 0.5f, 0}}}};
  const Glb file(MakeGltf({"test \"one\"", character, &targets, {"first", "second"}, {red, std::nullopt}, {{"walk", animation}}}));

  // The skeleton
  CHECK(file.Has("\"name\":\"test \\\"one\\\"\"") && file.Has("\"joints\":[2,3]"));
  CHECK(file.Has("\"name\":\"first\",\"translation\":[-0,-0,-0]") && file.Has("\"children\":[3]"));
  CHECK(file.Has("\"name\":\"second\",\"translation\":[0,2,0]"));
  const std::size_t inverse = file.After("\"inverseBindMatrices\":");
  CHECK(file.Count(inverse) == 2 && file.Float(inverse, 0) == 1 && file.Float(inverse, 15) == 1);
  // The second bone, column by column: x goes to y, y to -x, and the joint at 0, 2, 0 to the middle
  CHECK(IsNear(file.Float(inverse, 17), 1) && IsNear(file.Float(inverse, 20), -1) && IsNear(file.Float(inverse, 28), 2) && IsNear(file.Float(inverse, 29), 0));

  // The shape: every corner once, triangles that all face the same side, and none without a surface
  const std::size_t positions = file.After("\"POSITION\":"), weights = file.After("\"WEIGHTS_0\":");
  CHECK(file.Count(positions) == 4 && file.Float(positions, 7) == 3 && file.Has("\"min\":[0,0,0],\"max\":[1,3,0]"));
  CHECK(file.Float(weights, 12) == 0.75f && file.Float(weights, 13) == 0.25f && file.Float(weights, 14) == 0);
  const std::size_t first = file.After("\"indices\":"), second = file.After("\"indices\":", file.json.find("\"indices\":") + 1);
  CHECK(file.Count(first) == 6 && file.Count(second) == 3);
  for (const auto& [accessor, count] : {std::pair{first, 6u}, std::pair{second, 3u}})
    for (std::size_t i = 0; i + 2 < count; i += 3) {
      std::array<std::array<float, 2>, 3> at{};
      for (std::size_t corner = 0; corner < 3; ++corner)
        for (std::size_t axis = 0; axis < 2; ++axis)
          at[corner][axis] = file.Float(positions, 3 * file.Whole(accessor, i + corner) + axis);
      const float side = (at[1][0] - at[0][0]) * (at[2][1] - at[0][1]) - (at[1][1] - at[0][1]) * (at[2][0] - at[0][0]);
      CHECK(accessor == first ? side > 0 : side < 0); // the second strip starts one corner later, so its triangle faces the other side
    }
  CHECK(file.Has("\"targetNames\":[\"face_1\"]") && file.Has("\"max\":[0,0.5,0]"));

  // Materials and the picture. One that could not be read is left out.
  CHECK(file.Has("\"baseColorTexture\":{\"index\":0}") && !file.Has("\"index\":1") && !file.Has("missing"));
  CHECK(file.Has("\"alphaMode\":\"MASK\",\"doubleSided\":true"));
  const std::size_t png = file.After("\"byteOffset\":", file.Item("bufferViews", file.After("\"bufferView\":", file.Item("images", 0))));
  CHECK(png + 60 < file.data.size() && file.data[png + 1] == 'P' && Big32(&file.data[png + 16]) == 4 && Big32(&file.data[png + 20]) == 4);
  CHECK(Big32(&file.data[png + 29]) == Crc32(&file.data[png + 12], 17));
  // After the head: 8 bytes of the chunk, 2 and 5 of the packing, 1 for the filter
  const std::size_t pixel = png + 33 + 8 + 7 + 1;
  CHECK(file.data[pixel] == 200 && file.data[pixel + 1] == 30 && file.data[pixel + 2] == 10 && file.data[pixel + 3] == 255);

  // The animation: turn and place of each bone; what does not change has one key
  const std::size_t samplers = file.json.find("\"samplers\":[", file.json.find("\"name\":\"walk\""));
  std::array<std::size_t, 4> outputs{};
  std::size_t at = samplers;
  for (std::size_t& output : outputs) {
    at = file.json.find("\"output\":", at + 1);
    output = file.After("\"output\":", at);
  }
  CHECK(file.Count(outputs[0]) == 1 && file.Count(outputs[1]) == 2 && file.Float(outputs[1], 3) == 5);
  CHECK(file.Count(outputs[2]) == 1 && IsNear(file.Float(outputs[2], 2), 0.6f) && IsNear(file.Float(outputs[2], 3), 0.8f));
  CHECK(file.Count(outputs[3]) == 1 && file.Float(outputs[3], 1) == 2); // the offset from the parent

  CHECK(NameBones("other.atf", 2) == (std::vector<std::string>{"bone_00", "bone_01"}));
  const auto vexx = NameBones("data\\actors\\jinx\\jinx_model.atf", 54);
  CHECK(vexx.size() == 54 && vexx[17] == "forearm.R" && vexx[30] == "forearm.L" && vexx[53] == "belt_pouch");

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
