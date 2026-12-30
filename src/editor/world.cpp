#include "world.hpp"

#include "project.hpp" // FolderName
#include "solid_file.hpp"
#include "world_objects.hpp"

#include "collision/solid_world.hpp"
#include "files/custom_worlds.hpp"
#include "files/links.hpp" // SameName
#include "files/vector.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;
using Face = CollisionMesh::Face;

constexpr char kPart[] = "EDITOR_WORLD", kTitle[] = "TITLE";
constexpr double kGrid = 20000; // steps in the longest side of a map
constexpr std::uint32_t kLavaMaterial = 1;

constexpr SurfaceInfo kInfos[kSurfaces] = {
    {"Plain", "Nothing special", {150, 150, 150}},
    {"Climbable", "Vexx climbs on it with his claws, like on the vines of Timberdale", {90, 210, 90}},
    {"Ledge", "The ground above a wall: Vexx can hang on its edge and pull himself up", {255, 220, 60}},
    {"Monkey bar", "The underside of something: Vexx can hang from it and move along", {80, 190, 255}},
    {"Slippery", "Vexx slides down", {240, 100, 230}},
    {"No wall jump", "A wall that Vexx cannot hold on to", {255, 150, 50}},
    {"Lava", "It kills Vexx and the enemies", {255, 50, 40}},
    {"Not solid", "Vexx goes through it, for leaves, water or fences", {40, 60, 130}},
};

std::uint32_t FlagsOf(Surface surface) {
  switch (surface) {
  case Surface::Climbable: return Face::kClimbable << 16;
  case Surface::Ledge: return Face::kLedge << 16;
  case Surface::MonkeyBar: return Face::kMonkeyBar << 16;
  case Surface::Slippery: return Face::kSlippery << 16;
  case Surface::NoWallGrab: return Face::kNoWallGrab << 16;
  case Surface::Lava: return kLavaMaterial;
  default: return 0;
  }
}

// Like 1:3,4,5,0;6,7,8,1;2:...  First the surface, then the triangles that have it
std::string WritePaint(const std::map<FaceMark, Surface>& paint) {
  std::string out;
  for (std::size_t i = 1; i < kSurfaces; ++i) {
    bool isFirst = true;
    for (const auto& [mark, surface] : paint) {
      if (surface != static_cast<Surface>(i))
        continue;
      if (std::exchange(isFirst, false))
        out += std::to_string(i) + ":";
      for (std::size_t part = 0; part < mark.size(); ++part)
        out += std::to_string(mark[part]) + (part + 1 < mark.size() ? "," : ";");
    }
  }
  return out;
}

bool ReadPaint(std::string_view text, std::map<FaceMark, Surface>& out) {
  Surface surface = Surface::Plain;
  const char *at = text.data(), *const end = at + text.size();
  const auto number = [&](std::int32_t& value) {
    const auto result = std::from_chars(at, end, value);
    if (result.ec != std::errc() || result.ptr == end)
      return '\0';
    at = result.ptr + 1;
    return *result.ptr;
  };
  while (at < end) {
    FaceMark mark{};
    char next = number(mark[0]);
    if (next == ':') {
      if (mark[0] < 1 || mark[0] >= static_cast<std::int32_t>(kSurfaces))
        return false;
      surface = static_cast<Surface>(mark[0]);
      next = number(mark[0]);
    }
    for (std::size_t part = 1; part < mark.size(); ++part) {
      if (next != ',')
        return false;
      next = number(mark[part]);
    }
    if (next != ';' || surface == Surface::Plain)
      return false;
    out[mark] = surface;
  }
  return true;
}

Vector NormalOf(const std::array<Vector, 3>& corners) { return Direction(Cross(corners[1] - corners[0], corners[2] - corners[0]), {}); }

TextNode Named(const char* name, const std::string& text, std::vector<TextNode> parts) {
  TextNode out;
  out.head = 0x40 | TextNode::kNamedGroup;
  out.name = name;
  out.text = text;
  out.parts = std::move(parts);
  return out;
}

// The file of a level, or of a thing that is only a model
std::vector<std::uint8_t> TypeFile(const std::string& name, const std::string& model, const std::string& list, const World* world = nullptr) {
  std::vector<TextNode> parts = {TextNode::Words("ACTOR_MESH", "$\\" + model, 1)};
  if (!list.empty())
    parts.push_back(TextNode::Words("ACTORINSTANCES", "$\\" + list, 1));
  std::vector<TextNode> variables; // that only the port knows
  if (world && world->lowest)
    variables.push_back(TextNode::Floats("VEXXED_LOWEST", {*world->lowest}, 2));
  if (world && !world->title.empty())
    variables.push_back(TextNode::Words(kTitleVariable, world->title, 2));
  if (!variables.empty())
    parts.push_back(TextNode::Group("ACTOR_VARIABLES", std::move(variables), 1));
  return TextDocument{"atr", {Named("ACTOR", "Y:\\" + name, std::move(parts))}}.Write();
}

std::string Stem(const std::string& level) { return level.substr(0, level.size() - 4); }

} // namespace

const std::string kSolidMaterials = "*MATERIAL = \"lava\"\n\t{\n\t\t*Types = 64\n\t\t*Flags = 0\n\t\t*Friction = -1.0\n\t\t*Damagees = 40\n"
                                    "\t\t*Damage = 100000.0\n\t\t*Dk = 6\n\t}\n"; // like that of the game

const SurfaceInfo& InfoOf(Surface surface) { return kInfos[static_cast<std::size_t>(surface)]; }

bool World::IsPart(const TextNode& node) { return SameName(node.name, kPart); }

std::optional<World> World::Read(const TextNode& node) {
  World out;
  const TextNode *const map = node.Find("MAP"), *const solid = node.Find("SOLID"), *const scale = node.Find("SCALE"), *const both = node.Find("BOTHSIDES"),
                 *const lowest = node.Find("LOWEST"), *const paint = node.Find("PAINT");
  if (!map || !scale || !(scale->Number() > 0) || !std::isfinite(scale->Number()))
    return std::nullopt;
  out.map = map->Text();
  if (const TextNode* const title = node.Find(kTitle))
    out.title = title->Text();
  out.solid = solid ? solid->Text() : "";
  out.scale = static_cast<float>(scale->Number());
  out.turn = VectorOf(node, "TURN");
  out.move = VectorOf(node, "MOVE");
  out.bothSides = both && both->Number() != 0;
  if (lowest)
    out.lowest = static_cast<float>(lowest->Number());
  if (paint && !ReadPaint(paint->Text(), out.paint))
    return std::nullopt;
  return out;
}

TextNode World::Write() const {
  TextNode out = Named(kPart, "", {});
  out.parts = {TextNode::Words(kTitle, title, 1), TextNode::Words("MAP", map, 1), TextNode::Words("SOLID", solid, 1), TextNode::Floats("SCALE", {scale}, 1),
               TextNode::Floats("TURN", {turn[0], turn[1], turn[2]}, 1), TextNode::Floats("MOVE", {move[0], move[1], move[2]}, 1),
               TextNode::Whole("BOTHSIDES", bothSides, 1)};
  if (lowest)
    out.parts.push_back(TextNode::Floats("LOWEST", {*lowest}, 1));
  out.parts.push_back(TextNode::Words("PAINT", WritePaint(paint), 1));
  return out;
}

std::optional<Key> FindWorld(const LevelDocument& document) {
  for (const Entry& entry : document.All())
    if (World::IsPart(*entry.node))
      return entry.key;
  return std::nullopt;
}

std::vector<FaceMark> MarksOf(const MapFile& map) {
  double size = 1e-6;
  for (std::size_t i = 0; i < 3; ++i)
    size = std::max(size, static_cast<double>(map.high[i]) - map.low[i]);
  size = std::exp2(std::ceil(std::log2(size))); // stays the same when the map grows a little
  std::vector<FaceMark> out;
  out.reserve(map.faces.size());
  for (const MapFile::Face& face : map.faces) {
    FaceMark mark{};
    for (std::size_t i = 0; i < 3; ++i) // from 0, 0, 0 on, so that a new part of the map elsewhere does not move the marks
      mark[i] = static_cast<std::int32_t>(std::lround((static_cast<double>(face.corners[0][i]) + face.corners[1][i] + face.corners[2][i]) / 3 / size * kGrid));
    const Vector normal = NormalOf(face.corners);
    std::size_t axis = 0;
    for (std::size_t i = 1; i < 3; ++i)
      axis = std::fabs(normal[i]) > std::fabs(normal[axis]) + 0.01f ? i : axis;
    mark[3] = static_cast<std::int32_t>(axis * 2 + (normal[axis] < 0));
    out.push_back(mark);
  }
  return out;
}

// This mark, or one beside it
static auto FindNear(const std::map<FaceMark, Surface>& paint, const FaceMark& mark) {
  auto found = paint.find(mark);
  for (std::int32_t i = 0; i < 27 && found == paint.end() && !paint.empty(); ++i)
    found = paint.find({mark[0] + i % 3 - 1, mark[1] + i / 3 % 3 - 1, mark[2] + i / 9 - 1, mark[3]});
  return found;
}

void EraseMark(std::map<FaceMark, Surface>& paint, const FaceMark& mark) {
  if (const auto found = FindNear(paint, mark); found != paint.end())
    paint.erase(found);
}

std::vector<Surface> SurfacesOf(const std::map<FaceMark, Surface>& paint, const std::vector<FaceMark>& marks) {
  std::vector<Surface> out;
  out.reserve(marks.size());
  for (const FaceMark& mark : marks) {
    const auto found = FindNear(paint, mark);
    out.push_back(found == paint.end() ? Surface::Plain : found->second);
  }
  return out;
}

CollisionMesh MakeSolid(const MapFile& map, const std::vector<Surface>& surfaces, const World& world) {
  constexpr float kFlat = 1e-7f; // square meters
  const Matrix place = world.Place();
  CollisionMesh front;
  std::map<Vector, std::uint32_t> known;
  for (std::size_t i = 0; i < map.faces.size(); ++i) {
    if (surfaces[i] == Surface::Air)
      continue;
    std::array<Vector, 3> corners;
    for (std::size_t corner = 0; corner < 3; ++corner)
      corners[corner] = Transform(place, map.faces[i].corners[corner]);
    if (Length(Cross(corners[1] - corners[0], corners[2] - corners[0])) < kFlat)
      continue;
    Face face{{}, NormalOf(corners), FlagsOf(surfaces[i])};
    for (std::size_t corner = 0; corner < 3; ++corner) {
      const auto [found, isNew] = known.try_emplace(corners[corner], static_cast<std::uint32_t>(front.corners.size()));
      if (isNew)
        front.corners.push_back(corners[corner]);
      face.corners[corner] = found->second;
    }
    front.faces.push_back(face);
  }
  CollisionMesh back = front;
  MarkSmoothEdges(front);
  if (world.bothSides) {
    for (Face& face : back.faces) {
      std::swap(face.corners[1], face.corners[2]);
      face.normal = face.normal * -1.0f;
    }
    MarkSmoothEdges(back);
    front.faces.insert(front.faces.end(), back.faces.begin(), back.faces.end());
  }
  BuildTree(front);
  return front;
}

std::vector<std::size_t> FindLedges(const MapFile& map, const std::vector<Surface>& surfaces, const World& world) {
  constexpr float kFlat = 0.8f, kWall = 0.35f, kDrop = 1.8f, kBeside = 0.35f, kThin = 0.05f, kRoom = 1.3f, kShortest = 0.4f;
  SolidWorld solids;
  solids.Place(solids.AddMesh(MakeSolid(map, surfaces, world)), kNoChange);
  const Matrix place = world.Place();
  struct Side {
    std::size_t face, edge;
  };
  std::vector<std::array<Vector, 3>> corners;
  std::map<std::pair<Vector, Vector>, Side> sides;
  for (std::size_t i = 0; i < map.faces.size(); ++i) {
    auto& own = corners.emplace_back();
    for (std::size_t corner = 0; corner < 3; ++corner)
      own[corner] = Transform(place, map.faces[i].corners[corner]);
    for (std::size_t edge = 0; edge < 3 && surfaces[i] != Surface::Air; ++edge)
      sides[{own[edge], own[(edge + 1) % 3]}] = {i, edge};
  }
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const Vector normal = NormalOf(corners[i]);
    if (surfaces[i] != Surface::Plain || normal[1] < kFlat)
      continue;
    for (std::size_t edge = 0; edge < 3; ++edge) {
      const Vector &a = corners[i][edge], &b = corners[i][(edge + 1) % 3];
      const Vector outside = Direction(Cross(b - a, normal), {}); // away from the triangle
      const auto beside = sides.find({b, a});
      if (Length(b - a) < kShortest)
        continue;
      if (beside != sides.end()) { // the wall must go down from here
        const auto& other = corners[beside->second.face];
        const Vector wall = NormalOf(other);
        if (std::fabs(wall[1]) > kWall || Dot(wall, outside) < 0.5f || other[(beside->second.edge + 2) % 3][1] >= std::min(a[1], b[1]))
          continue;
      }
      // Room beside it for his body, and above it for the rest of him
      const Vector middle = (a + b) * 0.5f, inside = middle - outside * kBeside + Vector{0, 0.2f, 0};
      const Vector start = middle + outside * kBeside + Vector{0, 0.1f, 0};
      if (!solids.FindHit(start, {0, -kDrop, 0}, kThin) && !solids.FindHit(inside, {0, kRoom, 0}, kThin)) {
        out.push_back(i);
        break;
      }
    }
  }
  return out;
}

Neighbors::Neighbors(const MapFile& map) : m_beside(map.faces.size()) {
  std::map<std::pair<Vector, Vector>, std::vector<std::uint32_t>> sides;
  for (std::size_t i = 0; i < map.faces.size(); ++i) {
    m_normals.push_back(NormalOf(map.faces[i].corners));
    for (std::size_t edge = 0; edge < 3; ++edge) {
      const Vector &a = map.faces[i].corners[edge], &b = map.faces[i].corners[(edge + 1) % 3];
      sides[std::minmax(a, b)].push_back(static_cast<std::uint32_t>(i));
    }
  }
  for (const auto& [ends, faces] : sides)
    for (const std::uint32_t face : faces)
      for (const std::uint32_t other : faces)
        if (face != other)
          m_beside[face].push_back(other);
}

std::vector<std::size_t> Neighbors::FlatAround(std::size_t face, float degrees) const {
  std::vector<std::size_t> out = {face};
  const float least = std::cos(degrees * 3.14159265f / 180);
  std::vector<bool> isKnown(m_beside.size());
  isKnown[face] = true;
  for (std::size_t i = 0; i < out.size() && degrees > 0; ++i)
    for (const std::uint32_t other : m_beside[out[i]])
      if (!isKnown[other] && Dot(m_normals[out[i]], m_normals[other]) >= least) {
        isKnown[other] = true;
        out.push_back(other);
      }
  return out;
}

bool IsWorldName(const std::string& level) { return IsCustomWorld(level); }

std::string WorldName(const std::string& title) {
  const std::string name = FolderName(title);
  return std::string(kCustomLevels) + name + "\\" + name + ".atr";
}

LevelDocument EmptyLevel() {
  std::string ignored;
  return *LevelDocument::Read(TextDocument{"ati", {}}.Write(), ignored);
}

std::optional<GameFilesOut> BuildModels(const std::string& level, const MapFile& map, const Matrix& place, std::vector<std::string>& names, std::string& error) {
  const auto models = map.Write(place, error);
  if (models.empty())
    return std::nullopt;
  GameFilesOut out;
  for (std::size_t i = 0; i < models.size(); ++i) {
    const std::string stem = Stem(level) + (i == 0 ? "" : "_" + std::to_string(i + 1));
    out[stem + ".glb"] = models[i];
    out[stem + ".mtf"] = WriteSolidFile({}, "");
    names.push_back(stem + ".mtf");
  }
  return out;
}

std::optional<GameFilesOut> BuildWorld(const std::string& level, const LevelDocument& document, const MapFile& map, const MapFile* solid, std::string& error) {
  const auto key = FindWorld(document);
  const auto world = key ? World::Read(*document.Find(*key)) : std::nullopt;
  if (!world) {
    error = "its settings are damaged";
    return std::nullopt;
  }
  std::vector<std::string> models;
  auto out = BuildModels(level, map, world->Place(), models, error);
  if (!out)
    return std::nullopt;
  const MapFile& ground = solid ? *solid : map;
  const CollisionMesh mesh = MakeSolid(ground, SurfacesOf(world->paint, MarksOf(ground)), *world);
  (*out)[models[0]] = WriteSolidFile(mesh, kSolidMaterials);
  const std::string list = Stem(level) + ".ati";
  (*out)[level] = TypeFile(level, models[0], list, &*world);
  // The level itself has only one model. The others are objects that nobody can touch.
  LevelDocument whole = document;
  NumberHearts(whole, level);
  for (std::size_t i = 1; i < models.size(); ++i) {
    const std::string type = Stem(models[i]) + ".atr";
    (*out)[type] = TypeFile(type, models[i], "");
    TextNode part = NewObject(type, "Map " + std::to_string(i + 1), {});
    *part.Find("ACTOR_VARIABLES") = TextNode::Group("ACTOR_VARIABLES", {TextNode::Floats("A_NDD", {-1}, 2), TextNode::Floats("A_MDD", {-1}, 2)}, 1);
    whole.Add(std::move(part), "");
  }
  (*out)[list] = whole.Write();
  return out;
}

} // namespace vexxed::editor
