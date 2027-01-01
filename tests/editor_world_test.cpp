// Tests of new worlds in the level editor: a map from another program, its collision, its paint, its files for the game, and its goals.
#include "editor/handles.hpp"
#include "editor/project.hpp"
#include "editor/solid_file.hpp"
#include "editor/world.hpp"
#include "editor/world_objects.hpp"

#include "collision/solid_world.hpp"
#include "files/custom_worlds.hpp"
#include "files/level_music.hpp"
#include "files/mods.hpp"
#include "mods/glb_parse.hpp"

#include <algorithm>
#include <bit>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>

using namespace vexxed;
using namespace vexxed::editor;
using namespace vexxed::vector_math;
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.01f) { return std::fabs(a - b) < most; }
static bool Near(const Vector& a, const Vector& b, float most = 0.01f) { return Near(a[0], b[0], most) && Near(a[1], b[1], most) && Near(a[2], b[2], most); }

static void Little(Bytes& out, std::uint32_t value) {
  for (int i = 0; i < 4; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

// A map made of boxes and floors, as a .glb file. The parts of the second material have a picture beside the file.
struct Map {
  std::array<std::vector<Vector>, 2> points; // three for each triangle

  void Quad(const Vector& a, const Vector& b, const Vector& c, const Vector& d, std::size_t material = 0) {
    points[material].insert(points[material].end(), {a, b, c, a, c, d});
  }
  void Floor(float x0, float x1, float z0, float z1, float y, std::size_t material = 0) {
    Quad({x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}, material);
  }
  void Box(float x0, float x1, float z0, float z1, float y0, float y1, std::size_t material = 0) {
    Floor(x0, x1, z0, z1, y1, material);
    Quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, material);
    Quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, material);
    Quad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, material);
    Quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, material);
  }
  // `more`: is put into the node of the map, such as a scale
  Bytes Build(const std::string& more = "", const std::string& picture = "") const {
    Bytes data;
    std::string views, accessors, parts;
    for (std::size_t i = 0; i < points.size(); ++i) {
      if (points[i].empty())
        continue;
      const std::string number = std::to_string(std::count(views.begin(), views.end(), '{')), comma = views.empty() ? "" : ",";
      views += comma + "{\"buffer\":0,\"byteOffset\":" + std::to_string(data.size()) + ",\"byteLength\":" + std::to_string(points[i].size() * 12) + "}";
      accessors += comma + "{\"bufferView\":" + number + ",\"componentType\":5126,\"type\":\"VEC3\",\"count\":" + std::to_string(points[i].size()) + "}";
      parts += comma + "{\"attributes\":{\"POSITION\":" + number + "},\"material\":" + std::to_string(i) + "}";
      for (const Vector& point : points[i])
        for (const float value : point)
          Little(data, std::bit_cast<std::uint32_t>(value));
    }
    std::string text = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0" + more + "}],\"meshes\":[{\"primitives\":[" + parts +
                       "]}],\"materials\":[{\"name\":\"grass\"},{\"name\":\"stone\"" +
                       (picture.empty() ? "" : ",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":1}}") + "}]," +
                       (picture.empty() ? "" : "\"textures\":[{\"source\":0},{\"source\":1}],\"images\":[{\"uri\":\"unused.png\"},{\"uri\":\"" + picture + "\"}],") +
                       "\"accessors\":[" + accessors + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(data.size()) + "}]}";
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

static void TestHearts() {
  std::string error;
  auto document = LevelDocument::Read(TextDocument{"ati", {}}.Write(), error);
  CHECK(document);
  if (!document)
    return;
  LevelDocument mine = *document;
  const Key jars = PutJarHeart(mine, {0, 1, 0}, 50);
  std::vector<Key> added;
  for (int i = 0; i < 5; ++i)
    added.push_back(mine.Add(NewWorldObject(kHeart, "Heart", {float(i), 0, 0}), "Add"));
  const auto item = [](const LevelDocument& in, Key key) { return static_cast<int>(in.Find(key)->Find("ACTOR_VARIABLES")->Find("A_HII")->Number()); };
  LevelDocument world = mine, level = mine;
  NumberHearts(world, "data\\levels\\custom\\bob\\bob.atr");
  NumberHearts(level, "data\\levels\\a\\a.atr");
  std::set<int> items;
  for (const Key key : added) {
    CHECK(item(world, key) > kShardHeart && item(world, key) <= 81 && item(level, key) > 100 && item(level, key) < 1000);
    items.insert(item(world, key));
    items.insert(item(level, key));
  }
  CHECK(items.size() == 10 && item(world, jars) == 9);
  LevelDocument fewer = mine; // the others keep theirs
  fewer.Remove({added[0]});
  NumberHearts(fewer, "data\\levels\\custom\\bob\\bob.atr");
  CHECK(item(fewer, added[4]) == item(world, added[4]));
}

static fs::path Folder() { return fs::temp_directory_path() / "vexxed-editor-world-test"; }

static std::shared_ptr<const MapFile> Open(const Bytes& file) {
  std::string error;
  const fs::path path = Folder() / "map.glb";
  CHECK(WriteWholeFile(path, file, error));
  auto out = MapFile::Open(path, error);
  if (!out)
    std::printf("%s\n", error.c_str());
  return out;
}

static CollisionMesh SolidOf(const MapFile& map, const World& world = {}) { return MakeSolid(map, SurfacesOf(world.paint, MarksOf(map)), world.Place(), world.bothSides); }

// The written file is the same mesh again, and every triangle is in each leaf that it touches: rays find the same with and without the tree.
static void TestSolidFile() {
  Map map;
  map.Floor(-40, 40, -40, 40, 0);
  std::mt19937 random(7);
  std::uniform_real_distribution<float> place(-38, 36), size(0.3f, 4);
  for (int i = 0; i < 300; ++i) {
    const float x = place(random), z = place(random), y = place(random) / 4 + 10;
    map.Box(x, x + size(random), z, z + size(random), y, y + size(random));
  }
  const auto file = Open(map.Build());
  CHECK(file && file->faces.size() == 2 + 300 * 10);
  if (!file)
    return;
  const CollisionMesh mesh = SolidOf(*file);
  std::string error;
  const auto again = CollisionMesh::Parse(WriteSolidFile(mesh, kSolidMaterials), error);
  CHECK(again && again->corners == mesh.corners && again->faceLists == mesh.faceLists && again->nodes.size() == mesh.nodes.size() && again->materials.size() == 1);
  if (!again)
    return;
  for (std::size_t i = 0; i < mesh.faces.size(); ++i)
    CHECK(again->faces[i].corners == mesh.faces[i].corners && again->faces[i].flags == mesh.faces[i].flags);
  std::size_t most = 0;
  for (std::size_t i = 0; i < mesh.nodes.size(); ++i) {
    CHECK(Near(again->nodes[i].low, mesh.nodes[i].low, 0.001f) && again->nodes[i].children == mesh.nodes[i].children);
    most = std::max<std::size_t>(most, mesh.nodes[i].children.empty() ? mesh.nodes[i].faces : 0);
  }
  CHECK(mesh.nodes.size() > 50 && most <= 60);
  CollisionMesh flat = mesh; // one node with everything
  flat.nodes = {{mesh.nodes[0].low, mesh.nodes[0].high, {}, 0, static_cast<std::uint32_t>(mesh.faces.size())}};
  flat.faceLists.clear();
  for (std::uint32_t i = 0; i < mesh.faces.size(); ++i)
    flat.faceLists.push_back(i);
  int hits = 0;
  std::uniform_real_distribution<float> way(-20, 20);
  for (int i = 0; i < 1500; ++i) {
    const Vector from = {place(random), place(random) / 4 + 12, place(random)}, along = {way(random), way(random), way(random)};
    const auto a = FindHit(*again, from, along, 0.4f), b = FindHit(flat, from, along, 0.4f);
    CHECK(a.has_value() == b.has_value() && (!a || Near(a->fraction, b->fraction, 0.0005f)));
    hits += a.has_value();
  }
  CHECK(hits > 300);
  CHECK(!CollisionMesh::HasCollision(WriteSolidFile({}, "")));

  // The original game goes from a part to its first child and on to the next one beside it (Iff::seekForm), and it wants the box
  // "Boun" in the collision (CCollisionOctree::Load). So it finds: FILE > COLL > STAT > Boun.
  const Bytes written = WriteSolidFile(mesh, kSolidMaterials);
  const auto word = [&](std::size_t at) { return static_cast<std::int32_t>(written[at] << 24 | written[at + 1] << 16 | written[at + 2] << 8 | written[at + 3]); };
  const auto find = [&](std::int32_t parent, const char* name) {
    for (std::int32_t part = word(8 + 24 * static_cast<std::size_t>(parent) + 12); part >= 0; part = word(8 + 24 * static_cast<std::size_t>(part) + 8))
      if (std::equal(name, name + 4, written.begin() + 8 + 24 * part))
        return part;
    return -1;
  };
  const std::int32_t collision = find(0, "COLL"), group = collision < 0 ? -1 : find(collision, "STAT"), box = group < 0 ? -1 : find(group, "Boun");
  CHECK(collision > 0 && group > collision && box > group && find(group, "Face") > 0 && find(group, "OcNo") > 0 && find(collision, "MTRL") > 0);
  if (box > 0) {
    const std::size_t at = static_cast<std::size_t>(word(8 + 24 * static_cast<std::size_t>(box) + 16));
    float lowest = 0;
    const std::uint32_t bits = static_cast<std::uint32_t>(word(at + 8));
    std::memcpy(&lowest, &bits, 4);
    CHECK(word(8 + 24 * static_cast<std::size_t>(box) + 20) == 24 && Near(lowest, 0)); // the floor is the lowest of all
  }
}

static void TestEdges() {
  Map map;
  map.Floor(0, 10, 0, 10, 0);                              // faces 0 and 1
  map.Quad({10, 0, 10}, {10, 5, 10}, {10, 5, 0}, {10, 0, 0}); // 2 and 3: a wall at its end that looks back to it
  map.Quad({0, 0, 0}, {0, -5, 0}, {0, -5, 10}, {0, 0, 10}); // 4 and 5: goes down from the other end
  const auto file = Open(map.Build());
  const CollisionMesh mesh = SolidOf(*file);
  CHECK(Near(mesh.faces[0].normal, {0, 1, 0}) && Near(mesh.faces[2].normal, {-1, 0, 0}) && Near(mesh.faces[4].normal, {-1, 0, 0}));
  const auto skips = [&](std::size_t face, const Vector& a, const Vector& b) {
    for (std::size_t i = 0; i < 3; ++i)
      if (mesh.corners[mesh.faces[face].corners[i]] == a && mesh.corners[mesh.faces[face].corners[(i + 1) % 3]] == b)
        return mesh.faces[face].SkipsEdge(i);
    CHECK(false);
    return false;
  };
  CHECK(skips(0, {10, 0, 10}, {0, 0, 0}) && skips(1, {0, 0, 0}, {10, 0, 10})); // across the floor
  CHECK(skips(1, {10, 0, 10}, {10, 0, 0}));                                    // to the wall that goes up
  CHECK(!skips(0, {0, 0, 0}, {0, 0, 10}));                                     // to the one that goes down
  CHECK(!skips(0, {0, 0, 10}, {10, 0, 10}));                                   // nothing is there
}

static void TestPaint() {
  Map map;
  map.Floor(0, 10, 0, 10, 0);
  map.Box(20, 30, 0, 10, 0, 5, 1);
  const auto file = Open(map.Build());
  const auto marks = MarksOf(*file);
  World world;
  world.map = "somewhere/map.glb";
  world.scale = 0.5f;
  world.move = {1, 2, 3};
  world.lowest = -12.5f;
  world.hour = 20.5f;
  world.daySeconds = 0;
  world.music = "/tune.wav";
  world.picture = "/picture.png";
  world.paint = {{marks[0], Surface::Climbable}, {marks[1], Surface::Lava}, {marks[2], Surface::Air}, {marks[5], Surface::Climbable}};
  const auto again = World::Read(world.Write());
  CHECK(again && *again == world);
  TextNode damaged = world.Write();
  damaged.Find("PAINT")->SetText("1:3,4,5;");
  CHECK(!World::Read(damaged));
  damaged.Find("PAINT")->SetText("9:3,4,5,0;");
  CHECK(!World::Read(damaged));

  const auto surfaces = SurfacesOf(world.paint, marks);
  CHECK(surfaces[0] == Surface::Climbable && surfaces[1] == Surface::Lava && surfaces[2] == Surface::Air && surfaces[3] == Surface::Plain);
  std::string error;
  const auto mesh = CollisionMesh::Parse(WriteSolidFile(SolidOf(*file, world), kSolidMaterials), error);
  CHECK(mesh && mesh->faces.size() == file->faces.size() - 1);
  CHECK(mesh && mesh->Kinds(mesh->faces[0]) == CollisionMesh::Face::kClimbable && mesh->MaterialOf(mesh->faces[1]) && mesh->MaterialOf(mesh->faces[1])->Hurts(8) &&
        mesh->MaterialOf(mesh->faces[1])->damageKind == 6 && mesh->Kinds(mesh->faces[2]) == 0);
  CHECK(mesh && Near(mesh->corners[0], {1, 2, 3}));

  // The same map after more work in Blender: another order, a part that is new, and tiny differences
  Map later;
  later.Box(12, 14, 2, 4, 0, 1, 1);
  later.Box(20, 30, 0, 10, 0, 5, 1);
  later.Floor(0, 10.0002f, 0, 10, 0);
  const auto second = Open(later.Build());
  const auto kept = SurfacesOf(world.paint, MarksOf(*second));
  CHECK(std::count(kept.begin(), kept.end(), Surface::Plain) == static_cast<std::ptrdiff_t>(kept.size()) - 4);

  // Two sides
  world.bothSides = true;
  world.paint.clear();
  const CollisionMesh both = SolidOf(*file, world);
  CHECK(both.faces.size() == file->faces.size() * 2 && FindHit(both, {3, 0, 5}, {0, 5, 0}, 0.1f)); // the floor is at 2 now
  world.bothSides = false;
  CHECK(!FindHit(SolidOf(*file, world), {3, 0, 5}, {0, 5, 0}, 0.1f));

  const Neighbors neighbors(*file);
  CHECK(neighbors.FlatAround(0, 0).size() == 1 && neighbors.FlatAround(0, 10).size() == 2 && neighbors.FlatAround(2, 10).size() == 2 && neighbors.FlatAround(2, 95).size() == 10);
}

static void TestLedges() {
  Map map;
  map.Floor(-20, 20, -20, 20, 0);  // 0, 1: its end is open, with nothing below
  map.Box(0, 4, 0, 4, 0, 3, 1);    // from 2 on: high enough
  map.Box(10, 14, 0, 4, 0, 1, 1);  // from 12 on: he steps up there
  map.Box(-10, -6, 0, 4, 0, 3, 1); // from 22 on: high enough, but there is no room above it
  map.Quad({-10, 3.5f, 0}, {-6, 3.5f, 0}, {-6, 3.5f, 4}, {-10, 3.5f, 4}, 1);
  const auto file = Open(map.Build());
  std::vector<std::size_t> tops;
  for (std::size_t i = 0; i < file->faces.size(); ++i) {
    const auto& corners = file->faces[i].corners;
    if (corners[0][1] == 3 && corners[1][1] == 3 && corners[2][1] == 3 && corners[0][0] >= 0)
      tops.push_back(i);
  }
  auto found = FindLedges(*file, SurfacesOf({}, MarksOf(*file)), kNoChange, false);
  std::erase_if(found, [&](std::size_t i) { return file->faces[i].corners[0][1] == 0; }); // the end of the floor counts too
  CHECK(tops.size() == 2 && found == tops);
}

static void TestParts() {
  Map map;
  for (int i = 0; i < 50; ++i)
    map.Box(static_cast<float>(i * 3), static_cast<float>(i * 3 + 2), 0, 2, 0, 2, static_cast<std::size_t>(i % 2));
  std::string error;
  const auto missing = Open(map.Build("", "stone%20wall.png"));
  CHECK(missing && missing->Write(kNoChange, error).empty() && error.find("stone wall.png") != std::string::npos);
  CHECK(WriteWholeFile(Folder() / "stone wall.png", {1, 2, 3, 4, 5}, error));
  const auto file = Open(map.Build(",\"scale\":[1,1,-1]", "stone%20wall.png")); // turned inside out by the mirror, so that it must be corrected
  const Matrix place = PlaceObject({5, 0, 0}, {0, 90, 0}, {2, 2, 2});
  const auto parts = file->Write(place, error, 120);
  CHECK(parts.size() == 5 && file->materials == std::vector<std::string>({"grass", "stone"}));
  std::size_t count = 0;
  for (const auto& part : parts) {
    const auto again = Open(part);
    CHECK(again && again->faces.size() <= 120);
    for (std::size_t i = 0; again && i < again->faces.size(); ++i, ++count)
      for (std::size_t corner = 0; corner < 3; ++corner)
        CHECK(count < file->faces.size() && Near(again->faces[i].corners[corner], Transform(place, file->faces[count].corners[corner]), 0.001f));
    const auto document = glb::Document::Parse(part, error);
    const auto& images = glb::Get(document->json, "images");
    if (images.is_array()) { // only the picture that is used, and it is inside
      CHECK(images.size() == 1 && document->json["textures"].size() == 1);
      const auto view = document->ReadView(images[0]["bufferView"].get<std::size_t>());
      CHECK(view && std::equal(view->begin(), view->end(), Bytes{1, 2, 3, 4, 5}.begin()));
    }
  }
  CHECK(count == file->faces.size());
  CHECK(!MapFile::Open(Folder() / "nothing.glb", error) && !error.empty());
  const auto outside = Open(map.Build("", "../stone.png"));
  CHECK(outside && outside->Write(kNoChange, error).empty());
}

static double Value(const TextNode& node, const char* name) { return node.Find(name) ? node.Find(name)->Number() : -1; }

// A world as the editor makes it, as a mod, and read back as the game does
static void TestWorld() {
  Map map;
  map.Floor(-30, 30, -30, 30, 0);
  map.Box(8, 12, 8, 12, 0, 4, 1);
  const auto file = Open(map.Build());
  const std::string level = WorldName("Bob's  Battlefield!");
  CHECK(level == "data\\levels\\custom\\bob-s-battlefield\\bob-s-battlefield.atr" && IsWorldName(level) && !IsWorldName("data\\levels\\world1\\a.atr"));

  LevelDocument document = EmptyLevel();
  World world;
  world.map = "map.glb";
  world.scale = 2;
  world.lowest = -7;
  document.Add(world.Write(), "World");
  CHECK(FindWorld(document) && FindFloor(*file, world)[1] == 0);
  const Vector start = FindFloor(*file, world) + Vector{0, kVexxMiddle, 0};
  document.Add(NewWorldObject(kVexx, "Vexx", start), "Start");
  for (int i = 0; i < 6; ++i)
    document.Add(NewWorldObject(kJar, "Jar", {static_cast<float>(i), 0.6f, 0}), "Jar");
  const Key heart = PutJarHeart(document, {0, 1.5f, 5}, 50);
  CHECK(document.UndoLabel() == "Heart for six jars" && FindJarHeart(document) == heart && FindType(document, kDeity));
  CHECK(PutJarHeart(document, {0, 2, 5}, 51) == heart && CountType(document, kHeart) == 1);
  SetFog(document, {true, 5, 90, 1, {1, 0.5f, 0}}, 52);
  const Fog fog = FogOf(document);
  CHECK(fog.isOn && Near(fog.begin, 5) && Near(fog.end, 90) && Near(fog.color[0], 1) && Near(fog.color[1], 0.5f) && fog.color[2] == 0);

  // Music and sky from a level of the game
  LevelDocument other = EmptyLevel();
  other.Add(NewObject("data\\actors\\atmosphere_sky\\newsky\\newsky.atr", "Sky", {}), "");
  other.Add(NewObject("data\\actors\\lights\\sun\\sun.atr", "Sun", {}), "");
  other.Add(NewObject("data\\actors\\pickups\\a.atr", "Other", {}), "");
  CHECK(!CopyMusic(document, other, 53));
  const Key noisy = NeedDeity(other, 0);
  other.Change({noisy}, [](TextNode& node) {
    TextNode cause = TextNode::Group("CAUSE", {TextNode::Whole("AN", 512, 3)}, 2), event = TextNode::Group("EVENT", {}, 3);
    cause.head = event.head = static_cast<std::uint8_t>((cause.head & ~0x1F) | TextNode::kNamedGroup);
    cause.text = "Level.";
    event.text = "Hist";
    event.parts = {TextNode::Words("HSTF", "$\\Data\\History\\Game.hst", 4), TextNode::Whole("ITM", 109, 4), TextNode::Whole("VAL", 4, 4)};
    event.count = 3;
    node.parts.push_back(TextNode::Group("LINK", {cause, TextNode::Group("EVENTS", {event}, 2)}, 1));
  }, "");
  const std::size_t before = document.Find(*FindType(document, kDeity))->parts.size();
  CHECK(CopyMusic(document, other, 54) && CopyMusic(document, other, 55));
  CHECK(document.Find(*FindType(document, kDeity))->parts.size() == before + 1);
  CopySky(document, other, 56);
  CopySky(document, other, 57);
  CHECK(CountType(document, "data\\actors\\lights\\sun\\sun.atr") == 1 && CountType(document, "data\\actors\\pickups\\a.atr") == 0);

  Project project;
  project.author = "Someone";
  project.description = "Two\nlines";
  project.openLevel = level;
  project.levels.emplace(level, EditedLevel{"data\\levels\\custom\\bob-s-battlefield\\bob-s-battlefield.ati", document});
  std::string error;
  const auto again = Project::Read(project.Write(), [&](const std::string&, std::string&) { return std::optional(EditedLevel{"list", EmptyLevel()}); }, error);
  CHECK(again && again->levels.at(level).document.Write() == document.Write() && FindWorld(again->levels.at(level).document));

  const fs::path folder = Folder() / "mod";
  const auto build = [&](const std::string& name, const LevelDocument& from, std::string& problem) { return BuildWorld(name, from, *file, nullptr, problem); };
  CHECK(again && again->author == project.author && again->description == project.description);
  CHECK(ExportMod(project, folder, build, error));
  CHECK(ReadModInfo(folder).author == "Someone" && ReadModInfo(folder).description == "Two lines");
  project.author = "Somebody";
  CHECK(ExportMod(project, folder, build, error) && ReadModInfo(folder).author == "Somebody");
  std::ofstream(folder / "mod.txt") << "name My own words\n";
  CHECK(ExportMod(project, folder, build, error) && ReadModInfo(folder).name == "My own words");
  const auto read = [&](const std::string& name, std::string& problem) -> std::optional<Bytes> {
    std::string path = name;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (path.find("custom") == std::string::npos) // the types of the game
      return TextDocument{"atr", {NewObject(name, "", {})}}.Write();
    const auto text = ReadWholeFile(folder / path, problem);
    return text ? std::optional(Bytes(text->begin(), text->end())) : std::nullopt;
  };
  const auto loaded = Level::Load(level, read, error);
  CHECK(loaded && loaded->lowest == -7.0f && loaded->objects.size() == 1 && loaded->solids.size() == 1 && loaded->unknown == 0);
  const auto solid = loaded ? read(loaded->solids[0].model, error) : std::nullopt;
  const auto mesh = solid ? CollisionMesh::Parse(*solid, error) : std::nullopt;
  CHECK(mesh && mesh->faces.size() == file->faces.size() && fs::exists(folder / "data/levels/custom/bob-s-battlefield/bob-s-battlefield.glb"));
  const auto list = TextDocument::Read(*read(project.levels.at(level).list, error), error);
  CHECK(list && std::none_of(list->parts.begin(), list->parts.end(), World::IsPart));

  // Its files go when the world goes, and other files of the folder stay.
  CHECK(WriteWholeFile(folder / "data/levels/custom/bob-s-battlefield/own.txt", {1}, error));
  project.levels.clear();
  CHECK(ExportMod(project, folder, build, error) && !fs::exists(folder / "data/levels/custom/bob-s-battlefield/bob-s-battlefield.glb") &&
        fs::exists(folder / "data/levels/custom/bob-s-battlefield/own.txt"));
}

static void TestProblems() {
  Map map;
  map.Floor(-30, 30, -30, 30, 0);
  map.Box(8, 12, 8, 12, 0, 4, 1);
  const auto file = Open(map.Build());
  const HitGround hit = [&](const Vector& from, const Vector& along) -> std::optional<GroundHit> {
    std::optional<GroundHit> out;
    for (const auto& face : file->faces)
      if (const auto distance = HitTriangle({from, along}, face.corners[0], face.corners[1], face.corners[2]); distance && (!out || *distance < out->distance))
        out = {*distance, Dot(along, Cross(face.corners[1] - face.corners[0], face.corners[2] - face.corners[0])) > 0};
    return out;
  };
  LevelDocument document = EmptyLevel();
  document.Add(World{.map = "map.glb"}.Write(), "");
  const auto has = [&](const std::string& text, std::vector<Key> keys = {}) {
    const auto problems = FindProblems(document, hit);
    return std::any_of(problems.begin(), problems.end(), [&](const Problem& one) { return one.text.find(text) != std::string::npos && one.keys == keys; });
  };
  CHECK(has("no place where he starts") && has("no heart") && has("no sky"));
  const Key vexx = document.Add(NewWorldObject(kVexx, "Vexx", {0, kVexxMiddle, 0}), "");
  document.Add(NewObject("data\\actors\\lights\\sun\\sun.atr", "", {}), "");
  CHECK(!has("no place where he starts") && !has("no sky") && !has("without ground") && !has("inside"));
  const Key jar = document.Add(NewWorldObject(kJar, "Jar", {10, 2, 10}), ""), far = document.Add(NewWorldObject(kShard, "Shard", {50, 2, 0}), "");
  CHECK(has("inside a wall", {jar}) && has("without ground", {far}) && has("only 1 of the 6") && has("only 1 of the 100"));
  document.Change({vexx}, [](TextNode& node) { SetVector(node, "POS", {0, 20, 0}); }, "");
  CHECK(has("objects are without ground", {vexx, far}));
  document.Change({vexx}, [](TextNode& node) { SetVector(node, "POS", {0, -3, 0}); }, "");
  CHECK(has("inside", {vexx, jar}));
  for (int i = 0; i < 5; ++i)
    document.Add(NewWorldObject(kJar, "Jar", {static_cast<float>(i), 0.6f, 3}), "");
  CHECK(has("no heart that they show"));
  const Key heart = PutJarHeart(document, {0, 1.5f, 6}, 9);
  CHECK(!has("no heart") && !has("not there"));
  const Key deity = *FindType(document, kDeity);
  document.Remove({heart});
  CHECK(has("not there", {deity}));
  document.Undo();
  CHECK(!has("not there", {deity}) && Value(*document.Find(heart)->Find("ACTOR_VARIABLES"), "HIDE") == -1);
}

static void TestScale() {
  Map map;
  map.Floor(-8000, 8000, -8000, 8000, 0);
  const auto large = Open(map.Build()), small = Open(map.Build(",\"scale\":[0.0001,0.0001,0.0001]")), good = Open(map.Build(",\"scale\":[0.01,0.01,0.01]"));
  CHECK(Near(GuessScale(*large), 0.01f, 0.001f) && Near(GuessScale(*small), 100, 1) && GuessScale(*good) == 1);
}

int main() {
  TestHearts();
  std::error_code ignored;
  fs::remove_all(Folder(), ignored);
  TestSolidFile();
  TestEdges();
  TestPaint();
  TestLedges();
  TestParts();
  TestWorld();
  TestProblems();
  TestScale();
  fs::remove_all(Folder(), ignored);
  if (failures == 0)
    std::puts("OK");
  return failures != 0;
}
