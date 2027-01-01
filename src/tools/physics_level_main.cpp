// Writes the test level for comparing the port with the original game (tools/physics_level.py, docs/notes/compare.md): one flat world that
// has every kind of ground that a comparison needs, each in a lane of its own, and the objects of a list. It is a world as the editor
// makes them, so the port loads it as a mod; tools/physics_level.py packs the same files for the original.
//
//     vexxed-physics-level FOLDER [OBJECTS]
//
// FOLDER becomes the mod. OBJECTS has lines of "type name x y z [degrees]", such as "data\actors\pickups\health\health.atr Health 5 0.7 10".
#include "editor/project.hpp"
#include "editor/world.hpp"
#include "editor/world_objects.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace vexxed;
using namespace vexxed::editor;
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

namespace {

void Little(Bytes& out, std::uint32_t value) {
  for (int i = 0; i < 4; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

// The ground, as triangles that look up or outwards
struct Map {
  std::vector<Vector> points; // three for each triangle

  void Quad(const Vector& a, const Vector& b, const Vector& c, const Vector& d) { points.insert(points.end(), {a, b, c, a, c, d}); }
  void Floor(float x0, float x1, float z0, float z1, float y) { Quad({x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}); }
  void Box(float x0, float x1, float z0, float z1, float y0, float y1) {
    Floor(x0, x1, z0, z1, y1);
    Quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0});
    Quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1});
    Quad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0});
    Quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1});
  }
  // Rises towards +x from the ground at x0, then goes on flat for `top` meters.
  void Ramp(float x0, float length, float z0, float z1, float degrees, float top) {
    const float x1 = x0 + length, height = length * std::tan(degrees * 3.14159265f / 180);
    Quad({x0, 0, z0}, {x0, 0, z1}, {x1, height, z1}, {x1, height, z0});
    points.insert(points.end(), {{x0, 0, z0}, {x1, height, z0}, {x1, 0, z0}, {x0, 0, z1}, {x1, 0, z1}, {x1, height, z1}});
    Box(x1, x1 + top, z0, z1, 0, height);
  }
  Bytes Build() const {
    Bytes data;
    for (const Vector& point : points)
      for (const float value : point)
        Little(data, std::bit_cast<std::uint32_t>(value));
    std::string text = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],\"meshes\":[{\"primitives\":[{\"attributes\":"
                       "{\"POSITION\":0},\"material\":0}]}],\"materials\":[{\"name\":\"ground\"}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,"
                       "\"type\":\"VEC3\",\"count\":" + std::to_string(points.size()) + "}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" +
                       std::to_string(data.size()) + "}],\"buffers\":[{\"byteLength\":" + std::to_string(data.size()) + "}]}";
    text.resize((text.size() + 3) / 4 * 4, ' ');
    Bytes out;
    for (const std::size_t value : {std::size_t{0x46546C67}, std::size_t{2}, 28 + text.size() + data.size(), text.size(), std::size_t{0x4E4F534A}})
      Little(out, static_cast<std::uint32_t>(value));
    out.insert(out.end(), text.begin(), text.end());
    Little(out, static_cast<std::uint32_t>(data.size()));
    Little(out, 0x004E4942);
    out.insert(out.end(), data.begin(), data.end());
    return out;
  }
};

// The lanes go towards +x and are 10 m wide; their middles are 20 m apart. docs/notes/compare.md has the same table.
Map Ground() {
  Map map;
  map.Floor(-120, 120, -120, 120, 0);
  // z = 0: flat, for walking, jumps, skids and slides. Behind the start two platforms to fall from, 6 m and 15 m high.
  map.Box(-50, -40, -5, 5, 0, 6);
  map.Box(-80, -70, -5, 5, 0, 15);
  // Slopes: easy, steeper, just walkable, and too steep (a wall begins at 45 degrees)
  map.Ramp(0, 10, 15, 25, 15, 8);
  map.Ramp(0, 10, 35, 45, 30, 8);
  map.Ramp(0, 10, 55, 65, 40, 8);
  map.Ramp(0, 10, 75, 85, 50, 8);
  // z = -20: steps of 0.2 m, 0.36 m (the highest that he walks up), 0.5 m and 1 m, then a wall that is too high to reach
  map.Box(0, 3, -25, -15, 0, 0.2f);
  map.Box(3, 6, -25, -15, 0, 0.56f);
  map.Box(6, 9, -25, -15, 0, 1.06f);
  map.Box(9, 12, -25, -15, 0, 2.06f);
  map.Box(12, 14, -25, -15, 0, 12);
  // z = -40: two walls 4 m apart, for wall jumps; he starts between them
  map.Box(0, 2, -45, -35, 0, 14);
  map.Box(6, 8, -45, -35, 0, 14);
  // z = -60: ledges to hang on, 1.6 m, 2.2 m and 3 m high
  map.Box(0, 4, -65, -55, 0, 1.6f);
  map.Box(10, 14, -65, -55, 0, 2.2f);
  map.Box(20, 24, -65, -55, 0, 3);
  // z = -80: a gap of 4 m and one of 7 m between platforms 2 m high
  map.Box(-10, 0, -85, -75, 0, 2);
  map.Box(4, 14, -85, -75, 0, 2);
  map.Box(21, 31, -85, -75, 0, 2);
  return map;
}

} // namespace

int main(int argc, char* argv[]) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: vexxed-physics-level FOLDER [OBJECTS]\n");
    return 2;
  }
  const fs::path folder = argv[1];
  std::string error;
  fs::create_directories(folder.parent_path() / "map");
  const fs::path glb = folder.parent_path() / "map" / "map.glb";
  if (!WriteWholeFile(glb, Ground().Build(), error)) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }
  const auto map = MapFile::Open(glb, error);
  if (!map) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }
  const std::string level = "data\\levels\\custom\\physics\\physics.atr";
  LevelDocument document = EmptyLevel();
  World world;
  world.title = "Physics";
  world.map = "map.glb";
  world.lowest = -50;
  world.daySeconds = 0;
  document.Add(world.Write(), "World");
  document.Add(NewWorldObject(kVexx, "Vexx", {-10, kVexxMiddle, 0}), "Start");
  if (argc > 2) {
    std::ifstream list(argv[2]);
    for (std::string line; std::getline(list, line);) {
      std::istringstream words(line);
      std::string type, name;
      Vector place{};
      float degrees = 0;
      if (line.empty() || line[0] == '#' || !(words >> type >> name >> place[0] >> place[1] >> place[2]))
        continue;
      words >> degrees;
      TextNode object = NewObject(type, name, place);
      for (TextNode& part : object.parts)
        if (part.name == "ROT")
          part = TextNode::Floats("ROT", {0, degrees, 0}, 1);
      document.Add(std::move(object), "Object");
    }
  }
  Project project;
  project.author = "Vexxed";
  project.description = "The level for comparing the port with the original game";
  project.openLevel = level;
  project.levels.emplace(level, EditedLevel{"data\\levels\\custom\\physics\\physics.ati", document});
  const auto build = [&](const std::string& name, LevelDocument& from, std::string& problem) { return BuildWorld(name, from, *map, nullptr, problem); };
  if (!ExportMod(project, folder, build, error)) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }
  std::printf("%s\n", level.c_str());
  return 0;
}
