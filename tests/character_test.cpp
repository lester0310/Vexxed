// Tests of the character reader with a character made here, so that no game file is needed.
#include "files/character.hpp"
#include "part_builder.hpp"

#include <cstdio>

using vexxed::Character;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Put16(Bytes& out, std::initializer_list<int> values) {
  for (const int value : values) {
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value));
  }
}
static void Append(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }

struct Choices {
  int parent = 0;           // of the second bone
  int boneOffset = 64;      // that a group of vertices uses: 64 for each bone
  int vertexTotal = 4;      // how many vertices the file says it has
  std::uint32_t first = 1;  // vertex where the first group starts
  int lastVertex = 3;       // number that the strip uses
  std::uint32_t material = 0;
  std::uint32_t start = 0;  // of the piece in the commands
  float number = 1;         // a coordinate of a vertex
};

static Bytes Make(const Choices& choices) {
  Builder b;
  const auto mesh = b.Add(b.Add(0xFFFFFFFFu, "FILE"), "MESH");
  b.Add(mesh, "TYPE", Data(2u));
  const auto skeleton = b.Add(mesh, "SKEL");
  b.Add(skeleton, "HDR", Data(2u));
  Bytes bones = Data(11u, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 0.0f, 0.0f, 0.0f, 1.0f);
  Put16(bones, {-1, 0, -1, 1});
  Append(bones, Data(12u, 0.0f, 0.0f, 0.0f, 0.0f, 7.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f));
  Put16(bones, {choices.parent, 0, -1, -1});
  b.Add(skeleton, "BONE", bones);
  const auto materials = b.Add(mesh, "MTRL");
  b.Add(materials, "RNST", Data(0u, 0u, 0u));
  b.Add(materials, "MTRL", Data(0u, 1.0f, 0u, 1u, 0u));
  b.Add(mesh, "VRTS", Data(1u, 0.25f, 0.5f));

  Bytes vertices;
  Put16(vertices, {10, choices.vertexTotal});
  // One bone: a group of one vertex, which is the second of two.
  Put16(vertices, {1, choices.boneOffset, 1});
  Put(vertices, choices.first);
  Put16(vertices, {2});
  Append(vertices, Data(9.0f, 9.0f, 9.0f, 0.0f, 0.0f, 1.0f));
  Append(vertices, Data(choices.number, 2.0f, 3.0f, 0.0f, 1.0f, 0.0f));
  // Two bones: the normal of the first vertex follows the first bone, that of the second the other.
  Put16(vertices, {1, 0, 64, 1, 1});
  Put(vertices, 0u);
  Put16(vertices, {2});
  Append(vertices, Data(-4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.75f, 0.25f));
  Append(vertices, Data(0.0f, 5.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.5f));
  // Three bones: the third weight is what is missing.
  Put16(vertices, {1, 0, 64, 0, 0, 0, 1});
  Put(vertices, 0u);
  Put16(vertices, {1});
  Append(vertices, Data(0.0f, 0.0f, 6.0f, 1.0f, 0.0f, 0.0f, 0.5f, 0.25f));
  b.Add(mesh, "OPS", vertices);

  Bytes commands{0x98};
  Put16(commands, {3, 0, 0, 0, 1, 1, 0, choices.lastVertex, 2, 0});
  commands.resize(32);
  Bytes lists = Data(32u);
  Append(lists, commands);
  b.Add(mesh, "DLST", lists);
  Bytes pieces;
  Put16(pieces, {1});
  Append(pieces, Data(choices.material, 32u, choices.start));
  b.Add(mesh, "CNKS", pieces);
  return b.Finish();
}

int main() {
  std::string error;
  const Bytes good = Make({});
  const auto character = Character::Parse(good, error);
  CHECK(character.has_value());
  if (character) {
    CHECK(character->bones.size() == 2 && character->bones[0].parent == -1 && character->bones[1].parent == 0);
    CHECK(character->bones[0].restMove[2] == 3 && character->bones[0].offset[0] == 4 && character->bones[0].restTurn[3] == 1);
    CHECK(character->bones[1].nameCrc == 12 && character->bones[1].offset[1] == 7 && character->bones[1].restTurn[1] == 1);
    CHECK(character->coordinates.size() == 1 && character->coordinates[0][1] == 0.5f);
    CHECK(character->vertices.size() == 4);
    const auto& v = character->vertices;
    CHECK(v[0].position[0] == 1 && v[0].normal[1] == 1 && v[0].bones[0] == 1 && v[0].normalBone == 1 && v[0].weights[0] == 1);
    CHECK(v[1].position[0] == -4 && v[1].normalBone == 0 && v[1].bones[1] == 1 && v[1].weights[1] == 0.25f);
    CHECK(v[2].position[1] == 5 && v[2].normalBone == 1 && v[2].weights[2] == 0);
    CHECK(v[3].position[2] == 6 && v[3].normalBone == 0 && v[3].weights[2] == 0.25f);
    CHECK(character->low[0] == -4 && character->high[1] == 5 && character->high[2] == 6);
    CHECK(character->pieces.size() == 1 && character->pieces[0].commands.size() == 32);
  }

  const auto bad = [&](auto&& change) {
    Choices choices;
    change(choices);
    return !Character::Parse(Make(choices), error);
  };
  CHECK(bad([](Choices& c) { c.parent = 1; }));
  CHECK(bad([](Choices& c) { c.parent = -1; }));
  CHECK(bad([](Choices& c) { c.boneOffset = 128; }));
  CHECK(bad([](Choices& c) { c.boneOffset = 32; }));
  CHECK(bad([](Choices& c) { c.vertexTotal = 3; }));
  CHECK(bad([](Choices& c) { c.vertexTotal = 5; }));
  CHECK(bad([](Choices& c) { c.first = 2; }));
  CHECK(bad([](Choices& c) { c.first = 0xFFFFFFFFu; }));
  CHECK(bad([](Choices& c) { c.lastVertex = 4; }));
  CHECK(bad([](Choices& c) { c.material = 1; }));
  CHECK(bad([](Choices& c) { c.material = 0xFFFFFFFFu; }));
  CHECK(bad([](Choices& c) { c.start = 1; }));
  CHECK(bad([](Choices& c) { c.number = std::bit_cast<float>(0x7FC00000u); })); // not a number

  CHECK(!Character::Parse({}, error));
  for (std::size_t size = 0; size < good.size(); ++size)
    CHECK(!Character::Parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
