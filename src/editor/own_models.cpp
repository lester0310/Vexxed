#include "own_models.hpp"

#include "kinds.hpp"
#include "project.hpp" // FolderName
#include "solid_file.hpp"

#include "files/links.hpp" // SameName

#include <nlohmann/json.hpp>

#include <bit>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr char kPart[] = "EDITOR_MODEL";
constexpr BlockInfo kInfos[kBlocks] = {
    {"Box", "A block with straight sides: floors, walls, steps", {3, 1, 3}},
    {"Ramp", "Goes up from one side to the other", {3, 2, 5}},
    {"Round", "A round platform or a column", {4, 0.5f, 4}},
    {"Ring", "Vexx goes through it. For races, see \"Against the clock\" in the list Action", {3, 3, 1.5f}},
};

using Corners = std::vector<std::array<Vector, 3>>;

void AddFlat(Corners& out, const std::vector<Vector>& around) { // seen from outside, against the clock
  for (std::size_t i = 2; i < around.size(); ++i)
    out.push_back({around[0], around[i - 1], around[i]});
}

// 1 m in each direction, with its foot at height 0 and in the middle
Corners CornersOf(Block block) {
  Corners out;
  constexpr float h = 0.5f;
  if (block == Block::Round) {
    constexpr int kSides = 24;
    std::vector<Vector> top, bottom;
    for (int i = 0; i < kSides; ++i) {
      const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / kSides, x = h * std::sin(angle), z = h * std::cos(angle);
      top.push_back({x, 1, z});
      bottom.insert(bottom.begin(), {x, 0, z});
    }
    AddFlat(out, top);
    AddFlat(out, bottom);
    for (std::size_t i = 0; i < kSides; ++i) {
      const Vector &a = top[i], &b = top[(i + 1) % kSides];
      AddFlat(out, {{a[0], 0, a[2]}, {b[0], 0, b[2]}, b, a});
    }
    return out;
  }
  if (block == Block::Ring) { // around 0, 0, 0
    constexpr int kSides = 28, kAround = 6;
    constexpr float kTube = 0.055f, kDeep = 0.09f;
    const auto at = [](int side, int part) {
      const float turn = 2 * std::numbers::pi_v<float> * static_cast<float>(side) / kSides, angle = 2 * std::numbers::pi_v<float> * static_cast<float>(part) / kAround;
      const float radius = h - kTube + kTube * std::cos(angle);
      return Vector{radius * std::cos(turn), radius * std::sin(turn), kDeep * std::sin(angle)};
    };
    for (int side = 0; side < kSides; ++side)
      for (int part = 0; part < kAround; ++part)
        AddFlat(out, {at(side, part), at(side + 1, part), at(side + 1, part + 1), at(side, part + 1)});
    return out;
  }
  const float front = block == Block::Ramp ? 0.0f : 1.0f; // the height at larger z
  AddFlat(out, {{-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}});
  AddFlat(out, {{-h, front, h}, {h, front, h}, {h, 1, -h}, {-h, 1, -h}});
  AddFlat(out, {{h, 0, -h}, {-h, 0, -h}, {-h, 1, -h}, {h, 1, -h}});
  if (block == Block::Ramp) {
    AddFlat(out, {{-h, 0, -h}, {-h, 0, h}, {-h, 1, -h}});
    AddFlat(out, {{h, 0, h}, {h, 0, -h}, {h, 1, -h}});
    return out;
  }
  AddFlat(out, {{-h, 0, h}, {h, 0, h}, {h, 1, h}, {-h, 1, h}});
  AddFlat(out, {{-h, 0, -h}, {-h, 0, h}, {-h, 1, h}, {-h, 1, -h}});
  AddFlat(out, {{h, 0, h}, {h, 0, -h}, {h, 1, -h}, {h, 1, h}});
  return out;
}

void Little(std::vector<std::uint8_t>& out, std::size_t value) {
  for (int i = 0; i < 4; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

// The name of the type at this size, such as tree-1a2b3c4d_3000x1000x3000.atr, in millimeters. Two levels with the same one share it.
std::string AtSize(const std::string& type, const Vector& size) {
  std::string out = type.substr(0, type.size() - 4);
  for (std::size_t i = 0; i < 3 && size != Vector{1, 1, 1}; ++i)
    out += (i == 0 ? "_" : "x") + std::to_string(std::lround(size[i] * 1000));
  return out + ".atr";
}

} // namespace

const BlockInfo& InfoOf(Block block) { return kInfos[static_cast<std::size_t>(block)]; }

bool OwnModel::IsPart(const TextNode& node) { return SameName(node.name, kPart); }

std::optional<OwnModel> OwnModel::Read(const TextNode& node) {
  OwnModel out;
  const auto words = [&](const char* name) {
    const TextNode* const part = node.Find(name);
    return part && part->IsText() ? part->Text() : std::string();
  };
  const auto number = [&](const char* name, double other) {
    const TextNode* const part = node.Find(name);
    return part && part->IsNumber() && std::isfinite(part->Number()) ? part->Number() : other;
  };
  out.name = words("TITLE");
  out.type = words("TYPE");
  out.file = words("FILE");
  const auto block = static_cast<long>(number("BLOCK", 0)), surface = static_cast<long>(number("SURFACE", 0));
  out.scale = static_cast<float>(number("SCALE", 1));
  if (!IsOwnType(out.type) || block < 0 || block >= static_cast<long>(kBlocks) || surface < 0 || surface >= static_cast<long>(kSurfaces) || out.scale <= 0)
    return std::nullopt;
  out.block = static_cast<Block>(block);
  out.surface = static_cast<Surface>(surface);
  out.color = VectorOf(node, "COLOR", out.color);
  out.isSolid = number("SOLID", 1) != 0;
  out.bothSides = number("BOTHSIDES", 0) != 0;
  out.clear = ReadNames(words("CLEAR"));
  return out;
}

TextNode OwnModel::Write() const {
  TextNode out = TextNode::Group(kPart, {}, 0);
  out.parts = {TextNode::Words("TITLE", name, 1), TextNode::Words("TYPE", type, 1), TextNode::Words("FILE", file, 1), TextNode::Whole("BLOCK", static_cast<int>(block), 1),
               TextNode::Floats("COLOR", {color[0], color[1], color[2]}, 1), TextNode::Floats("SCALE", {scale}, 1), TextNode::Whole("SOLID", isSolid, 1),
               TextNode::Whole("BOTHSIDES", bothSides, 1), TextNode::Whole("SURFACE", static_cast<int>(surface), 1), TextNode::Words("CLEAR", WriteNames(clear), 1)};
  out.count = static_cast<std::uint16_t>(out.parts.size());
  return out;
}

bool IsOwnType(const std::string& type) { return type.starts_with(kOwnTypes) && type.ends_with(".atr") && type.size() > sizeof kOwnTypes + 4; }

std::string NewOwnType(const std::string& name) {
  // Two players can both have a tree, and use the mods of each other.
  char number[16];
  std::snprintf(number, sizeof number, "%08x", static_cast<unsigned>(std::random_device()()));
  const std::string file = FolderName(name).substr(0, 40) + "-" + number;
  return kOwnTypes + file + "\\" + file + ".atr";
}

std::vector<OwnEntry> OwnModelsOf(const LevelDocument& document) {
  std::vector<OwnEntry> out;
  for (const Entry& entry : document.All())
    if (OwnModel::IsPart(*entry.node))
      if (auto model = OwnModel::Read(*entry.node))
        out.push_back({entry.key, std::move(*model)});
  return out;
}

std::optional<OwnEntry> FindOwn(const LevelDocument& document, const std::string& type) {
  if (IsOwnType(type))
    for (OwnEntry& one : OwnModelsOf(document))
      if (one.model.type == type)
        return std::move(one);
  return std::nullopt;
}

Key AddOwnModel(LevelDocument& document, const OwnModel& model, unsigned gesture) { return document.Add(model.Write(), "Add the model " + model.name, gesture); }

void ChangeOwnModel(LevelDocument& document, Key key, const OwnModel& model, unsigned gesture) {
  document.Change({key}, [&](TextNode& node) {
    const long long id = IdOf(node);
    node = model.Write();
    node.parts.insert(node.parts.begin(), TextNode::Whole("ID", id, 1));
    node.count = static_cast<std::uint16_t>(node.parts.size());
  }, "Change the model " + model.name, gesture);
}

std::string LabelIn(const LevelDocument& document, const std::string& type) {
  const auto own = FindOwn(document, type);
  return own ? own->model.name : LabelOf(type);
}

Vector UsualScale(const LevelDocument& document, const std::string& type) {
  const auto own = FindOwn(document, type);
  return own && own->model.file.empty() ? InfoOf(own->model.block).usual : Vector{1, 1, 1};
}

std::shared_ptr<const MapFile> MakeBlock(Block block, const std::array<float, 3>& color) {
  std::vector<std::uint8_t> points, normals;
  std::size_t count = 0;
  for (const auto& corners : CornersOf(block)) {
    const Vector normal = Direction(Cross(corners[1] - corners[0], corners[2] - corners[0]), {0, 1, 0});
    for (const Vector& corner : corners) {
      ++count;
      for (std::size_t i = 0; i < 3; ++i) {
        Little(points, std::bit_cast<std::uint32_t>(corner[i]));
        Little(normals, std::bit_cast<std::uint32_t>(normal[i]));
      }
    }
  }
  using nlohmann::json;
  const std::size_t size = points.size();
  points.insert(points.end(), normals.begin(), normals.end());
  json text{{"asset", {{"version", "2.0"}}}, {"scene", 0}, {"scenes", json::array({{{"nodes", {0}}}})}, {"nodes", json::array({{{"mesh", 0}}})}};
  text["meshes"] = json::array({{{"primitives", json::array({{{"attributes", {{"POSITION", 0}, {"NORMAL", 1}}}, {"material", 0}}})}}});
  text["materials"] = json::array({{{"name", "block"}, {"pbrMetallicRoughness", {{"baseColorFactor", {color[0], color[1], color[2], 1}}}}}});
  text["accessors"] = json::array({{{"bufferView", 0}, {"componentType", 5126}, {"type", "VEC3"}, {"count", count}},
                                   {{"bufferView", 1}, {"componentType", 5126}, {"type", "VEC3"}, {"count", count}}});
  text["bufferViews"] = json::array({{{"buffer", 0}, {"byteOffset", 0}, {"byteLength", size}}, {{"buffer", 0}, {"byteOffset", size}, {"byteLength", size}}});
  text["buffers"] = json::array({{{"byteLength", points.size()}}});
  std::string words = text.dump();
  words.resize((words.size() + 3) / 4 * 4, ' ');
  std::vector<std::uint8_t> file;
  for (const std::size_t value : {std::size_t{0x46546C67}, std::size_t{2}, 28 + words.size() + points.size(), words.size(), std::size_t{0x4E4F534A}})
    Little(file, value);
  file.insert(file.end(), words.begin(), words.end());
  Little(file, points.size());
  Little(file, 0x004E4942);
  file.insert(file.end(), points.begin(), points.end());
  std::string ignored;
  return MapFile::Parse(std::move(file), {}, ignored);
}

std::optional<GameFilesOut> BuildOwn(const OwnModel& model, const std::string& type, const MapFile& map, const Vector& size, std::string& error) {
  const Matrix place = PlaceObject({}, {}, size * (model.file.empty() ? 1.0f : model.scale));
  if (map.faces.size() > MapFile::kMostTriangles) {
    error = "it has " + std::to_string(map.faces.size()) + " triangles, the most is " + std::to_string(MapFile::kMostTriangles);
    return std::nullopt;
  }
  auto drawn = map.Write(place, error, MapFile::kMostTriangles, model.clear);
  if (drawn.empty())
    return std::nullopt;
  const std::string stem = type.substr(0, type.size() - 4);
  GameFilesOut out;
  out[stem + ".glb"] = std::move(drawn.front());
  if (model.file.empty() && model.block == Block::Ring) {
    // With this code, an object is a zone as large as its size: a box around 0, 0, 0
    out[stem + ".mtf"] = WriteSolidFile(MakeSolid(map, std::vector<Surface>(map.faces.size(), Surface::Air), place, false), kSolidMaterials);
    out[type] = TypeFile(type, stem + ".mtf", "", {TextNode::Whole("TYPE", 128, 2), TextNode::Whole("TURNON", 1, 2), TextNode::Floats("A_ALP", {1}, 2), TextNode::Floats("A_NDD", {-1}, 2),
                                                   TextNode::Floats("A_MDD", {-1}, 2), TextNode::Floats("AU_D", {-1}, 2)}, "BoxRegion");
    return out;
  }
  std::vector<Surface> surfaces(map.faces.size(), model.isSolid ? model.surface : Surface::Air);
  if (model.isSolid && model.surface == Surface::Plain)
    for (const std::size_t face : FindLedges(map, surfaces, place, model.bothSides))
      surfaces[face] = Surface::Ledge;
  out[stem + ".mtf"] = WriteSolidFile(MakeSolid(map, surfaces, place, model.bothSides), kSolidMaterials);
  // The settings of the platforms of the game. Kind 1: an object. 256: something that Vexx is stopped by
  std::vector<TextNode> settings = {TextNode::Whole("TYPE", model.isSolid ? 257 : 1, 2), TextNode::Floats("A_ALP", {1}, 2), TextNode::Floats("A_NDD", {-1}, 2),
                                    TextNode::Floats("A_MDD", {-1}, 2), TextNode::Floats("AU_D", {-1}, 2), TextNode::Floats("FRICTION", {1}, 2), TextNode::Floats("ELASTICITY", {1}, 2)};
  if (model.isSolid) {
    settings.push_back(TextNode::Whole("COLLIDES", 8, 2));
    settings.push_back(TextNode::Whole("TOUCHES", 1024, 2));
  }
  out[type] = TypeFile(type, stem + ".mtf", "", std::move(settings));
  return out;
}

std::optional<GameFilesOut> BuildOwnModels(LevelDocument& document, const OpenOwn& open, std::string& error) {
  GameFilesOut out;
  for (const auto& [part, model] : OwnModelsOf(document)) {
    std::shared_ptr<const MapFile> map;
    for (const Entries all = document.All(); const Entry& entry : all) {
      if (!IsObject(*entry.node) || TypeOf(*entry.node) != model.type)
        continue;
      if (!map && !(map = open(model, error))) {
        error = "The model " + model.name + " cannot be used: " + error;
        return std::nullopt;
      }
      const bool isRing = model.file.empty() && model.block == Block::Ring; // it can be stretched, because nothing touches it
      const Vector size = isRing ? Vector{1, 1, 1} : VectorOf(*entry.node, "scale", {1, 1, 1});
      const std::string type = AtSize(model.type, size);
      if (!out.contains(type)) {
        auto files = BuildOwn(model, type, *map, size, error);
        if (!files) {
          error = "The model " + model.name + " cannot be used: " + error;
          return std::nullopt;
        }
        out.merge(*files);
      }
      document.Change({entry.key}, [&](TextNode& node) {
        node.text = "Y:\\" + type;
        if (!isRing)
          SetVector(node, "SCALE", {1, 1, 1});
      }, "");
    }
  }
  return out;
}

} // namespace vexxed::editor
