// Tests of the model reader with a model made here, so that no game file is needed.
#include "files/model.hpp"
#include "files/part_file.hpp"
#include "part_builder.hpp"

#include <cstdio>
#include <string>

using vexxed::Model;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

struct Choices {
  std::uint32_t type = 1;
  std::uint32_t material = 0;    // that the strips use
  std::uint32_t set = 7;         // of vertices that the strips use
  std::uint8_t command = 0x9E;   // triangle strip, vertex format 6
  std::uint8_t lastVertex = 2;   // number of the last position
  std::uint32_t positions = 3;   // how many the list says it has
  std::uint32_t triangles = 1;   // how many the piece says it has
  std::uint32_t texture = 0;     // that the material uses
  float right = 1;               // side of the box around the model
};

static Bytes Make(const Choices& choices) {
  Builder b;
  const auto file = b.Add(0xFFFFFFFFu, "FILE");
  const auto mesh = b.Add(file, "MESH");
  b.Add(mesh, "TYPE", Data(choices.type));
  const auto materials = b.Add(mesh, "MTRL");
  b.Add(materials, "TXTR", Text(std::string("Y:\\Data\\Textures\\Stone.TGA") + '\0'));
  Bytes layer = Data(1u, choices.texture, 0xFFFFFFFFu, 0u, 0.5f, 3u, 0u, 1u, 1u, 2.0f, 4.0f);
  layer.resize(80);
  b.Add(materials, "TXST", layer);
  b.Add(materials, "RNST", Data(1u, 0u, 0xFFFFFFFFu, 0u, 0u, 0u));
  b.Add(materials, "MTRL", Data(1u, 1.0f, 2u, 1u, 0u));
  const auto set = b.Add(mesh, "VARY");
  b.Add(set, "ID", Data(7u));
  Bytes positions = Data(0u, choices.positions, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
  positions.resize(positions.size() + 8); // the game's files have 8 spare bytes here
  b.Add(set, "POS", positions);
  b.Add(set, "UV0", Data(1u, 1u, 0x02000100u));
  b.Add(set, "UV1", Data(1u, 1u, 0u));
  b.Add(set, "RGBA", Data(1u, 0xFF006480u));
  b.Add(set, "NORM", Data(1u, 0x00004000u));
  const auto node = b.Add(mesh, "NODE");
  b.Add(node, "BBOX", Data(0.0f, 0.0f, 0.0f, choices.right, 1.0f, 2.0f));
  const auto inner = b.Add(node, "NODE");
  const auto strips = b.Add(inner, "GEOM");
  b.Add(strips, "MTRL", Data(choices.material, choices.set));
  Bytes commands{choices.command, 0, 3};
  for (std::uint8_t i = 0; i < 3; ++i) {
    const Bytes vertex{0, i == 2 ? choices.lastVertex : i, 0, 0, 0, 0, 0, 0, 0, 0};
    commands.insert(commands.end(), vertex.begin(), vertex.end());
  }
  commands.resize(64);
  b.Add(strips, "STRP", commands);
  const auto sorted = b.Add(inner, "AGEO");
  b.Add(sorted, "SIZE", Data(choices.triangles));
  b.Add(sorted, "MTRL", Data(0u));
  Bytes triangle;
  for (std::uint32_t i = 0; i < 39; ++i)
    i >= 10 && i < 13 ? Put(triangle, 0x01020304u * (i - 9)) : Put(triangle, static_cast<float>(i));
  b.Add(sorted, "TRIS", triangle);
  return b.Finish();
}

static void TestMotion() {
  using Layer = vexxed::MaterialSet::Layer;
  const auto at = [](Layer::Motion motion, float seconds) {
    Layer layer;
    layer.motion = motion;
    layer.periods = {4, 0};
    layer.amplitude = 2;
    layer.offset = 0.5f;
    layer.moveU = 10;
    return layer.Move(seconds);
  };
  const auto near = [](float a, float b) { return a - b < 0.001f && b - a < 0.001f; };
  using enum Layer::Motion;
  CHECK(at(None, 5)[0] == 10 && at(Forward, 5)[0] == 10 && at(Forward, 5)[1] == 0); // a quarter of 2, less 0.5
  CHECK(at(Backward, 5)[0] == 11 && at(ThereAndBack, 1)[0] == at(ThereAndBack, 3)[0] && at(ThereAndBack, 2)[0] == 11.5f);
  CHECK(near(at(Wave, 1)[0], 11.5f) && near(at(Wave, 3)[0], 9.5f));
  Layer back;
  back.motion = Forward;
  back.periods = {-4, 0};
  CHECK(back.Move(1)[0] == 0.75f);
}

int main() {
  TestMotion();
  std::string error;
  const Bytes good = Make({});
  const auto model = Model::Parse(good, error);
  CHECK(model.has_value());
  if (model) {
    CHECK(model->textureNames.size() == 1 && model->textureNames[0] == "data\\textures\\stone.tgax");
    CHECK(model->low[2] == 0 && model->high[2] == 2);
    CHECK(model->materials.size() == 1);
    const auto& material = model->materials[0];
    CHECK(material.twoSided && material.blending == Model::Blending::Transparent && material.layers.size() == 1);
    const auto& layer = material.layers[0];
    CHECK(layer.texture == 0 && layer.coordinates == 1 && layer.kind == Model::Layer::kLight && layer.opacity == 0.5f);
    CHECK(layer.scaleU == 2 && layer.scaleV == 4);
    CHECK(model->vertices.size() == 1);
    const auto& vertices = model->vertices[0];
    CHECK(!vertices.shortPositions && vertices.shortCoordinates[0] && vertices.positions.size() == 36);
    CHECK((vertices.coordinates[0] == Bytes{2, 0, 1, 0}) && (vertices.normals == Bytes{0, 0, 64}));
    // 255 stays, 0 becomes 76, 100 becomes 251: 100 to the power of 1.2 is 251, plus 0.3 of what is missing.
    CHECK((vertices.colors == Bytes{255, 76, 252, 128}));
    CHECK(model->strips.size() == 1 && model->strips[0].commands.size() == 64 && model->strips[0].vertices == 0);
    CHECK(model->triangles.size() == 1);
    const auto& corner = model->triangles[0].corners[1];
    CHECK(corner.position[0] == 4 && corner.position[2] == 6 && corner.color[0] == 2 && corner.color[3] == 8);
    CHECK(corner.coordinates[0][0] == 15 && corner.coordinates[1][1] == 22 && corner.normal[0] == 28);
    CHECK(model->triangles[0].center[0] == 34);
  }

  const auto bad = [&](auto&& change) {
    Choices choices;
    change(choices);
    return !Model::Parse(Make(choices), error);
  };
  CHECK(bad([](Choices& c) { c.type = 2; }));
  CHECK(bad([](Choices& c) { c.type = 3; }));
  CHECK(bad([](Choices& c) { c.material = 1; }));
  CHECK(bad([](Choices& c) { c.set = 8; }));
  CHECK(bad([](Choices& c) { c.right = -1; }));
  CHECK(bad([](Choices& c) { c.command = 0x9F; }));
  CHECK(bad([](Choices& c) { c.command = 0x61; })); // a command that would change the graphics chip's settings
  CHECK(bad([](Choices& c) { c.lastVertex = 3; }));
  CHECK(bad([](Choices& c) { c.positions = 4; }));
  CHECK(bad([](Choices& c) { c.positions = 0xFFFFFFFFu; }));
  CHECK(bad([](Choices& c) { c.triangles = 2; }));
  CHECK(bad([](Choices& c) { c.texture = 1; }));

  Choices hidden;
  hidden.material = 0xFFFFFFFFu;
  const auto withoutStrips = Model::Parse(Make(hidden), error);
  CHECK(withoutStrips && withoutStrips->strips.empty() && withoutStrips->triangles.size() == 1);

  CHECK(Model::IsModel(good) && !Model::HasSkeleton(good));
  Choices skeleton;
  skeleton.type = 2;
  CHECK(Model::HasSkeleton(Make(skeleton)));
  CHECK(!Model::IsModel({}) && !Model::Parse({}, error));
  // No cut-off file may be accepted: the last part is needed too.
  for (std::size_t size = 0; size < good.size(); ++size)
    CHECK(!Model::Parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
  Bytes loop = good;
  loop[8 + 24 + 7] = 5; // the second part says that a later part contains it
  CHECK(!Model::Parse(loop, error));

  CHECK(vexxed::NameOnDisc(nullptr, 0).empty());

  // Material flags 128 (blendedFilm) & 256 (ownTimer) + LOD detail selection
  {
    Model lodModel;
    lodModel.details.push_back({10.0f, {}, {}, {}, {}});
    lodModel.details.push_back({30.0f, {}, {}, {}, {}});
    CHECK(lodModel.DetailFor(5.0f) == Model::kBaseDetail);
    CHECK(lodModel.DetailFor(15.0f) == 0);
    CHECK(lodModel.DetailFor(35.0f) == 1);
  }
  {
    Builder b;
    const auto file = b.Add(0xFFFFFFFFu, "FILE");
    const auto mesh = b.Add(file, "MESH");
    const auto mtrl = b.Add(mesh, "MTRL");
    b.Add(mtrl, "TXTR", Bytes{'a', '.', 't', 'g', 'a'});
    b.Add(mtrl, "TXST", Data(0u, 0u, 0u, 0u, 1.0f, 1u, 0u, 0u, 0u, 1.0f, 1.0f));
    b.Add(mtrl, "RNST", Data(1u, 0u));
    b.Add(mtrl, "MTRL", Data(1u | 128u | 256u, 1.0f, 0u, 1u, 0u));
    const Bytes raw = b.Finish();
    std::string err;
    const auto parts = vexxed::ParseParts(raw, err);
    vexxed::MaterialSet set;
    CHECK(parts && vexxed::ReadMaterials(*parts, set) && set.materials.size() == 1);
    if (!set.materials.empty())
      CHECK(set.materials[0].twoSided && set.materials[0].blendedFilm && set.materials[0].ownTimer);
  }

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
