// Tests of building in the level editor: blocks and own models, white that becomes see-through, many objects at once, and groups.
#include "editor/own_models.hpp"
#include "editor/placing.hpp"
#include "editor/path_edit.hpp"
#include "editor/reach.hpp"

#include "collision/solid_world.hpp"
#include "files/collision.hpp"
#include "mods/glb_parse.hpp"
#include "mods/picture_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace vexxed;
using namespace vexxed::editor;
using namespace vexxed::vector_math;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.01f) { return std::fabs(a - b) < most; }
static bool Near(const Vector& a, const Vector& b, float most = 0.01f) { return Near(a[0], b[0], most) && Near(a[1], b[1], most) && Near(a[2], b[2], most); }

static LevelDocument Empty() {
  std::string error;
  return *LevelDocument::Read(TextDocument{"ati", {}}.Write(), error);
}

static OwnModel Named(const std::string& name) {
  OwnModel out;
  out.name = name;
  out.type = NewOwnType(name);
  return out;
}

static void TestParts() {
  OwnModel model = Named("My \"tree\"");
  model.file = "/maps/tree.glb";
  model.color = {0.25f, 0.5f, 1};
  model.scale = 2.5f;
  model.bothSides = true;
  model.isSolid = false;
  model.surface = Surface::Climbable;
  model.clear = {"leaves", "a \"b\", c"};
  const auto again = OwnModel::Read(model.Write());
  CHECK(again && *again == model);
  CHECK(IsOwnType(model.type));
  CHECK(!IsOwnType("data\\actors\\jinx\\jinx.atr"));
  CHECK(NewOwnType("tree") != NewOwnType("tree"));
  TextNode damaged = model.Write();
  damaged.Find("BLOCK")->SetNumbers({9});
  CHECK(!OwnModel::Read(damaged));

  LevelDocument document = Empty();
  const Key key = AddOwnModel(document, model, 1);
  CHECK(FindOwn(document, model.type) && FindOwn(document, model.type)->model == model);
  CHECK(LabelIn(document, model.type) == model.name);
  const long long id = IdOf(*document.Find(key));
  model.scale = 1;
  ChangeOwnModel(document, key, model, 2);
  CHECK(IdOf(*document.Find(key)) == id && FindOwn(document, model.type)->model.scale == 1);
  std::string error;
  CHECK(LevelDocument::Read(document.Write(), error)->All().empty()); // the game never gets it
}

// The volume tells whether all sides look outward.
static float Volume(const MapFile& map) {
  float out = 0;
  for (const auto& face : map.faces)
    out += Dot(face.corners[0], Cross(face.corners[1], face.corners[2])) / 6;
  return out;
}

static void TestBlocks() {
  const float volumes[] = {1, 0.5f, 0.776f};
  for (std::size_t i = 0; i < std::size(volumes); ++i) {
    const auto map = MakeBlock(static_cast<Block>(i), {1, 0, 0});
    CHECK(map);
    if (!map)
      continue;
    CHECK(Near(map->low, {-0.5f, 0, -0.5f}) && Near(map->high, {0.5f, 1, 0.5f}));
    CHECK(Near(Volume(*map), volumes[i]));
    std::string error;
    OwnModel model = Named("block");
    model.block = static_cast<Block>(i);
    const auto files = BuildOwn(model, model.type, *map, {4, 2, 6}, error);
    CHECK(files && files->size() == 3);
    if (!files)
      continue;
    const std::string stem = model.type.substr(0, model.type.size() - 4);
    const auto drawn = MapFile::Parse(files->at(stem + ".glb"), {}, error);
    CHECK(drawn && Near(drawn->low, {-2, 0, -3}) && Near(drawn->high, {2, 2, 3}));
    const std::string text(files->at(model.type).begin(), files->at(model.type).end());
    CHECK(text.find("COLLIDES") != std::string::npos);
  }
}

// It is a zone that can be seen: 1 m large around its middle, because the size of an object is that of its zone.
static void TestRing() {
  const auto map = MakeBlock(Block::Ring, {1, 0, 0});
  CHECK(map && Near(map->low, {-0.5f, -0.5f, map->low[2]}) && Near(map->high, {0.5f, 0.5f, map->high[2]}) && Volume(*map) > 0);
  LevelDocument document = Empty();
  OwnModel ring = Named("Ring");
  ring.block = Block::Ring;
  AddOwnModel(document, ring, 0);
  TextNode node = NewObject(ring.type, "ring", {});
  SetVector(node, "SCALE", {3, 4, 1});
  const Key key = document.Add(node, "");
  std::string error;
  const auto files = BuildOwnModels(document, [](const OwnModel& model, std::string&) { return MakeBlock(model.block, model.color); }, error);
  CHECK(files && files->contains(ring.type) && Near(VectorOf(*document.Find(key), "scale"), {3, 4, 1}));
  if (files)
    CHECK(std::string(files->at(ring.type).begin(), files->at(ring.type).end()).find("BoxRegion") != std::string::npos);
}

static void TestExport() {
  LevelDocument document = Empty();
  const OwnModel box = Named("Box"), unused = Named("Unused");
  AddOwnModel(document, box, 0);
  AddOwnModel(document, unused, 0);
  const auto add = [&](const Vector& size) {
    TextNode node = NewObject(box.type, "box", {1, 2, 3});
    SetVector(node, "SCALE", size);
    return document.Add(node, "");
  };
  const Key a = add({3, 1, 3}), b = add({3, 1, 3}), c = add({1, 1, 1});
  std::string error;
  const auto open = [](const OwnModel& model, std::string&) { return MakeBlock(model.block, model.color); };
  const auto files = BuildOwnModels(document, open, error);
  CHECK(files && files->size() == 6); // two sizes, and nothing for the one that nobody uses
  const std::string type = TypeOf(*document.Find(a));
  CHECK(type == TypeOf(*document.Find(b)) && type != box.type && TypeOf(*document.Find(c)) == box.type);
  CHECK(files && files->contains(type));
  CHECK(Near(VectorOf(*document.Find(a), "scale"), {1, 1, 1}) && Near(VectorOf(*document.Find(a), "pos"), {1, 2, 3}));
  const auto lost = [](const OwnModel&, std::string& why) { why = "gone"; return std::shared_ptr<const MapFile>(); };
  LevelDocument other = Empty();
  AddOwnModel(other, box, 0);
  other.Add(NewObject(box.type, "box", {}), "");
  CHECK(!BuildOwnModels(other, lost, error) && error.find("gone") != std::string::npos);
}

static void TestWhite() {
  PictureFile picture{4, 4, Bytes(64, 255)};
  for (std::size_t i = 0; i < 8; ++i) // the upper half is brown
    picture.pixels[i * 4] = 100, picture.pixels[i * 4 + 1] = 60, picture.pixels[i * 4 + 2] = 20;
  std::string error;
  const auto png = picture.WritePng();
  const auto same = PictureFile::Read(png, error);
  CHECK(same && same->pixels == picture.pixels);

  // A triangle with this picture inside of the file
  Bytes data;
  for (const float value : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f}) {
    std::uint8_t bytes[4];
    std::memcpy(bytes, &value, 4);
    data.insert(data.end(), bytes, bytes + 4);
  }
  data.insert(data.end(), png.begin(), png.end());
  const std::size_t length = png.size();
  data.resize((data.size() + 3) / 4 * 4);
  std::string text = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],)"
                     R"("materials":[{"name":"fence","pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],"textures":[{"source":0}],"images":[{"bufferView":2,"mimeType":"image/png"}],)"
                     R"("accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":3},{"bufferView":1,"componentType":5126,"type":"VEC2","count":3}],)"
                     R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":24},{"buffer":0,"byteOffset":60,"byteLength":)" +
                     std::to_string(length) + "}],\"buffers\":[{\"byteLength\":" + std::to_string(data.size()) + "}]}";
  text.resize((text.size() + 3) / 4 * 4, ' ');
  Bytes file;
  const auto little = [&](std::size_t value) {
    for (int i = 0; i < 4; ++i)
      file.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
  };
  for (const std::size_t value : {std::size_t{0x46546C67}, std::size_t{2}, 28 + text.size() + data.size(), text.size(), std::size_t{0x4E4F534A}})
    little(value);
  file.insert(file.end(), text.begin(), text.end());
  little(data.size());
  little(0x004E4942);
  file.insert(file.end(), data.begin(), data.end());

  const auto map = MapFile::Parse(file, {}, error);
  CHECK(map);
  if (!map)
    return;
  CHECK(map->FindWhite() == std::vector<std::string>{"fence"});
  const auto check = [&](const std::set<std::string>& clear, bool isClear) {
    const auto out = map->Write(kNoChange, error, MapFile::kMostTriangles, clear);
    CHECK(out.size() == 1);
    if (out.empty())
      return;
    const auto document = glb::Document::Parse(out[0], error);
    CHECK(document);
    const auto& json = document->json;
    CHECK((json["materials"][0].value("alphaMode", "") == "MASK") == isClear);
    const auto view = document->ReadView(json["images"][0]["bufferView"].get<std::size_t>());
    const auto shown = view ? PictureFile::Read(*view, error) : std::nullopt;
    CHECK(shown);
    if (!shown)
      return;
    CHECK(shown->pixels[3] == 255 && shown->pixels[0] == 100);
    CHECK(shown->pixels[63] == (isClear ? 0 : 255));
  };
  check({}, false);
  check({"fence"}, true);
  CHECK(ReadNames(WriteNames({"a", "b\"c"})) == (std::set<std::string>{"a", "b\"c"}));
  CHECK(ReadNames("nonsense").empty() && WriteNames({}).empty());
}

static void TestSpread() {
  const auto row = SpreadOut(Spread::Row, {0, 0, 0}, {8, 4, 0}, 5, 1);
  CHECK(row.size() == 5 && Near(row[0], {0, 0, 0}) && Near(row[2], {4, 2, 0}) && Near(row[4], {8, 4, 0}));
  CHECK(SpreadOut(Spread::Row, {1, 1, 1}, {8, 4, 0}, 1, 1).size() == 1);
  const auto circle = SpreadOut(Spread::Circle, {1, 0, 1}, {4, 0, 1}, 6, 1);
  CHECK(circle.size() == 6 && Near(circle[0], {4, 0, 1}));
  for (const Vector& place : circle)
    CHECK(Near(Length(place - Vector{1, 0, 1}), 3));
  const auto scattered = SpreadOut(Spread::Scatter, {0, 0, 0}, {10, 0, 0}, 20, 7);
  CHECK(scattered == SpreadOut(Spread::Scatter, {0, 0, 0}, {10, 0, 0}, 20, 7));
  for (std::size_t a = 0; a < scattered.size(); ++a) {
    CHECK(Length(scattered[a]) <= 10.01f);
    for (std::size_t b = 0; b < a; ++b)
      CHECK(Length(scattered[a] - scattered[b]) > 0.8f);
  }

  const Box still{{0, 0, 0}, {2, 1, 2}};
  CHECK(Near(SnapToBoxes({{2.2f, 0, 0.1f}, {4.2f, 1, 2.1f}}, {still}, {true, false, true}, 0.3f), {-0.2f, 0, -0.1f}));
  CHECK(Near(SnapToBoxes({{2.2f, 0, 5}, {4.2f, 1, 7}}, {still}, {true, true, true}, 0.3f), {0, 0, 0})); // not beside it
  CHECK(Near(SnapToBoxes({{2.2f, 0.2f, 0}, {4.2f, 1.2f, 2}}, {still}, {false, true, false}, 0.3f), {0, -0.2f, 0}));

  LevelDocument document = Empty();
  std::vector<Key> keys;
  for (const Vector& place : {Vector{0, 0, 0}, Vector{4, 3, 0}, Vector{10, 0, 0}})
    keys.push_back(document.Add(NewObject("data\\actors\\a\\a.atr", "a", place), ""));
  SpaceEvenly(document, keys, 1);
  CHECK(Near(VectorOf(*document.Find(keys[1]), "pos"), {5, 0, 0}));
  document.Undo();
  CHECK(Near(VectorOf(*document.Find(keys[1]), "pos"), {4, 3, 0}));
  LineUp(document, {keys[0], keys[1]}, 1, 2);
  CHECK(Near(VectorOf(*document.Find(keys[0]), "pos"), {0, 3, 0}));
}

static void TestGroups() {
  LevelDocument document = Empty();
  const OwnModel box = Named("Box");
  AddOwnModel(document, box, 0);
  const Key a = document.Add(NewObject(box.type, "platform", {10, 1, 10}), ""), b = document.Add(NewObject("data\\actors\\a\\a.atr", "enemy", {12, 1, 10}), "");
  AddPath(document, a, {4, 0, 0}, 1);
  CHECK(PathOf(document, a));
  const auto group = ReadGroup(WriteGroup(TakeGroup(document, {a, b}, {10, 0, 10})));
  CHECK(group.size() == 4); // two objects, a path and a model
  CHECK(ReadGroup("nonsense").empty());

  LevelDocument other = Empty();
  other.Add(NewObject("data\\actors\\a\\a.atr", "old", {}), "");
  const auto keys = PutGroup(other, group, {100, 5, 0}, "Group");
  CHECK(keys.size() == 2);
  CHECK(Near(VectorOf(*other.Find(keys[0]), "pos"), {100, 6, 0}) && Near(VectorOf(*other.Find(keys[1]), "pos"), {102, 6, 0}));
  const auto newPath = PathOf(other, keys[0]);
  CHECK(newPath && Near(PointsOf(*other.Find(*newPath)).front(), {100, 6, 0}));
  CHECK(OwnModelsOf(other).size() == 1 && FindOwn(other, box.type));
  PutGroup(other, group, {0, 0, 0}, "Group");
  CHECK(OwnModelsOf(other).size() == 1); // the same model once
  // The model has changed here meanwhile, so the group brings its own.
  OwnModel red = box;
  red.color = {1, 0, 0};
  ChangeOwnModel(other, FindOwn(other, box.type)->key, red, 9);
  const auto third = PutGroup(other, group, {0, 0, 0}, "Group");
  CHECK(OwnModelsOf(other).size() == 2 && TypeOf(*other.Find(third[0])) != box.type);
  std::set<long long> ids;
  for (const Entry& entry : other.All())
    CHECK(ids.insert(IdOf(*entry.node)).second);
}

// A flat piece of ground with its corners at x0, z0 and x1, z1, and a wall that looks to the inside
static void AddFloor(Terrain& out, float x0, float z0, float x1, float z1, float y) {
  out.faces.push_back({{{{x0, y, z0}, {x0, y, z1}, {x1, y, z1}}}});
  out.faces.push_back({{{{x0, y, z0}, {x1, y, z1}, {x1, y, z0}}}});
}
static void AddWall(Terrain& out, const Vector& a, const Vector& b, float height) {
  const Vector up{0, height, 0};
  out.faces.push_back({{a, b, b + up}, true});
  out.faces.push_back({{a, b + up, a + up}, true});
}
// Ground of 40 x 40 m with a hole of 10 x 10 m in its middle, so deep
static Terrain WithPit(float depth) {
  Terrain out;
  AddFloor(out, 0, 0, 40, 15, 0);
  AddFloor(out, 0, 25, 40, 40, 0);
  AddFloor(out, 0, 15, 15, 25, 0);
  AddFloor(out, 25, 15, 40, 25, 0);
  AddFloor(out, 15, 15, 25, 25, -depth);
  const Vector corners[] = {{15, -depth, 15}, {25, -depth, 15}, {25, -depth, 25}, {15, -depth, 25}};
  for (int i = 0; i < 4; ++i)
    AddWall(out, corners[i], corners[(i + 1) % 4], depth);
  out.start = {5, 0, 5};
  out.wanted = {{1, {20, 0.5f - depth, 20}}, {2, {35, 1, 35}}};
  return out;
}

static void TestReach() {
  CHECK(FindReach(WithPit(3)).traps.empty());
  CHECK(FindReach(WithPit(3)).unreached.empty());
  Terrain deep = WithPit(7);
  const Reach found = FindReach(deep);
  CHECK(found.hasStart && found.traps.size() == 1);
  if (!found.traps.empty()) {
    CHECK(Near(found.traps[0].area, 100, 12));
    CHECK(Near(found.traps[0].middle, {20, -7, 20}, 1));
  }
  CHECK(found.unreached.empty()); // he can fall in
  // A wall to climb, a platform or a deadly floor
  Terrain climbs = deep;
  climbs.carriers.push_back({{{15, -6, 20}, {15, -4, 20}, {15, -2, 20}, {15, 0, 20}}, 1.5f, 3, 1});
  CHECK(FindReach(climbs).traps.empty());
  Terrain kills = deep;
  kills.deadly.push_back({{15, -8, 15}, {25, -6, 25}});
  const Reach dead = FindReach(kills);
  CHECK(dead.traps.empty());
  CHECK(dead.unreached == std::vector<Key>{1});
  Terrain low = deep;
  low.lowest = -5;
  CHECK(FindReach(low).traps.empty());
  // A roof over it: nobody gets in
  Terrain closed = deep;
  AddFloor(closed, 14, 14, 26, 26, 0.1f);
  closed.faces[closed.faces.size() - 1].bothSides = closed.faces[closed.faces.size() - 2].bothSides = true;
  CHECK(FindReach(closed).traps.empty());
  CHECK(FindReach(closed).unreached == std::vector<Key>{1});

  // An island: near enough for a long jump, or not, and one that he can only fall down to
  const auto island = [](float gap, float height) {
    Terrain out;
    AddFloor(out, 0, 0, 20, 20, 0);
    AddFloor(out, 20 + gap, 0, 40 + gap, 20, height);
    out.start = {5, 0, 5};
    out.wanted = {{1, {30 + gap, height + 1, 10}}};
    return out;
  };
  CHECK(FindReach(island(6, 0)).unreached.empty());
  CHECK(FindReach(island(12, 0)).unreached.size() == 1);
  CHECK(FindReach(island(2, 3)).unreached.empty());
  CHECK(FindReach(island(2, 6)).unreached.size() == 1);
  CHECK(FindReach(island(2, -9)).unreached.empty());
  CHECK(FindReach(island(2, -9)).traps.size() == 1);
  // A hollow block with an updraft through it: nobody gets inside.
  Terrain hollow = island(2, 0);
  AddFloor(hollow, 2, 2, 12, 12, 8);
  AddFloor(hollow, 2, 2, 12, 12, 4);
  for (std::size_t i = hollow.faces.size() - 2; i < hollow.faces.size(); ++i)
    std::swap(hollow.faces[i].corners[0], hollow.faces[i].corners[1]);
  for (GroundFace& face : hollow.faces)
    face.bothSides = true;
  hollow.carriers.push_back({{{7, 0, 7}, {7, 5, 7}, {7, 10, 7}}});
  CHECK(FindReach(hollow).traps.empty());
  Terrain nowhere = island(2, 0);
  nowhere.start = {-30, 0, 0};
  CHECK(!FindReach(nowhere).hasStart);
  CHECK(!FindReach({}).hasStart);
}

int main() {
  TestReach();
  TestParts();
  TestBlocks();
  TestRing();
  TestExport();
  TestWhite();
  TestSpread();
  TestGroups();
  std::puts(failures == 0 ? "All tests passed." : "Some tests failed.");
  return failures == 0 ? 0 : 1;
}
