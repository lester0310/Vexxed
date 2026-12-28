#include "mods/glb_loader.hpp"

#include "files/other_consoles_parts.hpp"
#include "mods/glb_materials.hpp"
#include "mods/glb_parse.hpp"
#include "mods/glb_skeleton.hpp"
#include "tools/triangles.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;
using other::Put16;
using other::PutFloat;
using glb::Get;
using glb::GetIndex;
using glb::GetText;
using glb::Json;
using glb::Mat4;
using Pair = std::array<float, 2>;
using Color = std::array<std::uint8_t, 4>;

constexpr std::uint8_t kTriangles = 0x90;            // the command for the graphics chip, together with the vertex format
constexpr std::size_t kMostCorners = 65'535 / 3 * 3; // for one command
constexpr std::size_t kMostNumbers = 65'535;         // in one list

std::string FileStem(const std::string& name) {
  const std::size_t start = name.find_last_of("\\/") + 1; // 0 without a folder
  return name.substr(start, name.find_last_of('.') - start);
}

bool HasTooMany(std::size_t triangles, std::string& error) {
  if (triangles <= kMostGlbTriangles)
    return false;
  error = "the model has more than " + std::to_string(kMostGlbTriangles) + " triangles; use Decimate in Blender, or a simpler model";
  return true;
}

// -- What Blender loses ----------------------------------------------------------------------------------------------------

// What only the game's own model tells: the colours of its points, whose opacity mixes pictures, and its pieces. The game draws them in
// their order, and leaves out those that cannot be seen or that Vexx's shadow does not reach.
class OriginalShape {
public:
  explicit OriginalShape(const Model& model) {
    float size = 0;
    for (std::size_t i = 0; i < 3; ++i)
      size = std::max(size, model.high[i] - model.low[i]);
    m_step = std::max(size / 8192, 1e-6f);
    for (std::size_t piece = 0; piece < model.strips.size(); ++piece) {
      const Model::Strips& strips = model.strips[piece];
      const Model::Vertices& set = model.vertices[strips.vertices];
      for (const auto& triangle : ReadTriangles<std::array<std::uint16_t, 5>>(strips.commands)) {
        m_materials[strips.material].pieces.emplace(ToKey(Middle(set.Position(triangle[0][0]), set.Position(triangle[1][0]), set.Position(triangle[2][0]))), piece);
        for (const auto& corner : triangle) {
          Point point{set.Position(corner[0]), {}, {ReadPair(set, 0, corner[3]), ReadPair(set, 1, corner[4])}, {}};
          for (std::size_t i = 0; i < 3; ++i)
            point.normal[i] = static_cast<float>(static_cast<std::int8_t>(set.normals[std::size_t{corner[1]} * 3 + i])) / 64;
          std::copy_n(&set.colors[std::size_t{corner[2]} * 4], 4, point.color.begin());
          Add(strips.material, point);
        }
      }
    }
    for (const Model::Triangle& triangle : model.triangles) {
      m_sorted.insert(triangle.material);
      for (const auto& corner : triangle.corners)
        Add(triangle.material, {corner.position, corner.normal, corner.coordinates, corner.color});
    }
  }

  struct Point {
    Vector position, normal;
    std::array<Pair, 2> coordinates;
    Color color;
  };

  // The colour at this point. Several can lie at the same place, then the one that is most like this one counts. A place that the game's
  // model does not have gets the average of the material. `hasColor`: only the opacity is not known.
  Color Find(std::size_t material, const Point& wanted, bool hasColor) const {
    const auto known = m_materials.find(material);
    if (known == m_materials.end() || known->second.points.empty())
      return {255, 255, 255, 255};
    const Point* best = nullptr;
    float bestDifference = 0;
    const auto look = [&](const Key& key) {
      for (auto [at, end] = known->second.points.equal_range(key); at != end; ++at) {
        const Point& point = at->second;
        const float distance = Length(point.position - wanted.position) / m_step;
        if (distance >= 1)
          continue;
        float difference = distance + Length(point.normal - wanted.normal);
        for (std::size_t set = 0; set < 2; ++set)
          for (std::size_t i = 0; i < 2; ++i)
            difference += 10 * std::fabs(point.coordinates[set][i] - wanted.coordinates[set][i]);
        for (std::size_t i = 0; i < 3 && hasColor; ++i)
          difference += std::fabs(static_cast<float>(point.color[i]) - static_cast<float>(wanted.color[i])) / 4;
        if (!best || difference < bestDifference) {
          best = &point;
          bestDifference = difference;
        }
      }
    };
    const Key key = ToKey(wanted.position);
    for (std::int64_t i = 0; i < 27; ++i)
      look({key[0] + i % 3 - 1, key[1] + i / 3 % 3 - 1, key[2] + i / 9 - 1});
    if (best)
      return best->color;
    Color average;
    for (std::size_t i = 0; i < 4; ++i)
      average[i] = static_cast<std::uint8_t>(known->second.sum[i] / known->second.points.size());
    return average;
  }

  // The piece that this triangle belongs to, or nothing if it is new.
  std::optional<std::size_t> FindPiece(std::size_t material, const std::array<Vector, 3>& corners) const {
    const auto known = m_materials.find(material);
    if (known == m_materials.end())
      return std::nullopt;
    const Key key = ToKey(Middle(corners[0], corners[1], corners[2]));
    for (std::int64_t i = 0; i < 27; ++i) {
      const std::int64_t near = (i + 13) % 27; // the exact place first
      const auto piece = known->second.pieces.find({key[0] + near % 3 - 1, key[1] + near / 3 % 3 - 1, key[2] + near / 9 - 1});
      if (piece != known->second.pieces.end())
        return piece->second;
    }
    return std::nullopt;
  }

  // Whether the game draws the triangles of this material one by one, from back to front.
  bool IsSorted(std::size_t material) const { return m_sorted.contains(material); }

private:
  using Key = std::array<std::int64_t, 3>;
  struct Material {
    std::multimap<Key, Point> points;
    std::map<Key, std::size_t> pieces; // by the middle of a triangle
    std::array<std::uint64_t, 4> sum{};
  };

  static Vector Middle(const Vector& a, const Vector& b, const Vector& c) { return (a + b + c) * (1.0f / 3); }
  static Pair ReadPair(const Model::Vertices& set, std::size_t which, std::size_t number) {
    const auto one = [&](std::size_t i) {
      return set.shortCoordinates[which] ? static_cast<float>(static_cast<std::int16_t>(Big16(&set.coordinates[which][number * 4 + i * 2]))) / 512
                                         : BigFloat(&set.coordinates[which][number * 8 + i * 4]);
    };
    return {one(0), one(1)};
  }
  Key ToKey(const Vector& position) const {
    Key key;
    for (std::size_t i = 0; i < 3; ++i)
      key[i] = static_cast<std::int64_t>(std::floor(std::clamp(position[i] / m_step, -1e15f, 1e15f)));
    return key;
  }
  void Add(std::size_t number, const Point& point) {
    Material& material = m_materials[number];
    for (std::size_t i = 0; i < 4; ++i)
      material.sum[i] += point.color[i];
    material.points.emplace(ToKey(point.position), point);
  }

  float m_step = 1;
  std::map<std::size_t, Material> m_materials;
  std::set<std::size_t> m_sorted;
};

// -- Parts of both kinds ---------------------------------------------------------------------------------------------------

// One part of a mesh with one material, ready to use
struct Surface {
  glb::Points points;
  std::vector<glb::Triangle> triangles;
  std::size_t material = 0;
};

// Several materials can share a list of points, so not all of it needs to be in use.
std::size_t CountPoints(const Surface& surface) {
  std::vector<bool> isUsed(surface.points.positions.size());
  for (const glb::Triangle& triangle : surface.triangles)
    for (const std::uint32_t corner : triangle)
      isUsed[corner] = true;
  return static_cast<std::size_t>(std::count(isUsed.begin(), isUsed.end(), true));
}

class Reader {
public:
  Reader(const glb::Document& document, const MaterialSet& original, bool isCharacter, const std::string& name, const GlbPictures& pictures, GlbReport& report)
      : nodes(glb::FindNodes(document.json)), materials(glb::ReadMaterials(document, original, FileStem(name), isCharacter, pictures, report.warnings)),
        m_document(document), m_report(report) {}

  // The mesh of a node, with its points at `toGame`.
  std::vector<Surface> Read(const glb::MeshNode& node, const Mat4& toGame, const std::function<bool(const Json&, Surface&)>& change = {}) {
    std::vector<Surface> out;
    const Mat4 forNormals = glb::ForNormals(toGame);
    for (const Json& primitive : Get(Get(Get(m_document.json, "meshes"), node.mesh), "primitives")) {
      auto points = glb::ReadPoints(m_document, primitive);
      Surface surface;
      if (points)
        surface.triangles = glb::ReadTriangles(m_document, primitive, points->positions.size());
      if (!points || surface.triangles.empty()) {
        if (m_named.insert(node.name).second)
          m_report.warnings.push_back("A part of the mesh " + node.name + " has no triangles that can be read. It is left out.");
        continue;
      }
      surface.points = std::move(*points);
      if (surface.points.normals.empty())
        glb::AddNormals(surface.points, surface.triangles);
      for (Vector& position : surface.points.positions) {
        position = glb::MovePoint(toGame, position);
        if (!std::isfinite(Dot(position, position))) // the scale in the file makes no sense
          position = {0, 0, 0};
      }
      for (Vector& normal : surface.points.normals)
        normal = Direction(glb::TurnVector(forNormals, normal), {0, 1, 0});
      if (glb::IsMirrored(toGame))
        for (glb::Triangle& triangle : surface.triangles)
          std::swap(triangle[1], triangle[2]);
      const auto material = GetIndex(primitive, "material");
      surface.material = material && *material < materials.numbers.size() ? materials.numbers[*material] : materials.White();
      m_used.insert(surface.material);
      m_report.triangles += surface.triangles.size();
      if (!change || change(primitive, surface))
        out.push_back(std::move(surface));
    }
    return out;
  }

  // The texture coordinates in the two sets of the game
  std::array<std::vector<Pair>, 2> ReadCoordinates(const Surface& surface) {
    const auto& given = surface.points.coordinates;
    const glb::Placement& placement = materials.placements[surface.material];
    std::array<std::vector<Pair>, 2> out = given;
    out[placement.to] = given[placement.from].empty() ? given[0] : given[placement.from];
    if (given[1].empty() && placement.to != 1)
      m_withoutSecond.insert(surface.material);
    for (Pair& pair : out[placement.to])
      pair = placement.Apply(pair);
    for (auto& set : out)
      set.resize(surface.points.positions.size(), {0, 0});
    return out;
  }

  // Moves the materials and their pictures to the model.
  void Finish(MaterialSet& model, std::vector<std::optional<Film>>& textures, bool hasTwoSets) {
    std::size_t lostLights = 0;
    // Baked light and similar pictures lie on the second set of coordinates. Without it they would show nonsense.
    for (const std::size_t number : hasTwoSets ? m_withoutSecond : std::set<std::size_t>()) {
      auto& layers = materials.set.materials[number].layers;
      const auto lost = std::erase_if(layers, [&](const auto& layer) { return layer.coordinates == 1; });
      if (lost > 0)
        ++lostLights;
    }
    if (lostLights > 0)
      m_report.warnings.push_back("The baked light of " + std::to_string(lostLights) + " materials is lost, because their mesh has only one UV map.");
    // A material that nothing uses keeps its number, but not its pictures.
    for (std::size_t i = 0; i < materials.set.materials.size(); ++i) {
      if (!m_used.contains(i))
        materials.set.materials[i] = {};
      else
        ++(materials.origins[i] ? m_report.keptMaterials : m_report.newMaterials);
    }
    materials.RemoveUnused();
    m_report.newPictures = static_cast<std::size_t>(std::count_if(materials.pictures.begin(), materials.pictures.end(), [](const auto& film) { return film.has_value(); }));
    m_report.files = materials.files;
    model.materials = std::move(materials.set.materials);
    model.textureNames = std::move(materials.set.textureNames);
    textures = std::move(materials.pictures);
  }

  glb::Nodes nodes;
  glb::Materials materials;

private:
  const glb::Document& m_document;
  GlbReport& m_report;
  std::set<std::string> m_named;                  // meshes with a warning
  std::set<std::size_t> m_used, m_withoutSecond; // materials
};

// The JSON library throws an exception if a value has another type than expected.
template <typename Result, typename Load>
std::optional<Result> Guard(std::string& error, Load&& load) {
  try {
    return load();
  } catch (const std::exception&) {
    error = "the file is damaged: a value in its text has the wrong type";
    return std::nullopt;
  }
}

// -- Fixed models ----------------------------------------------------------------------------------------------------------

// Triangles that are drawn one by one, from back to front
void AddSorted(Model& model, const Surface& surface, const std::array<std::vector<Pair>, 2>& coordinates, const std::vector<Color>& colors) {
  const glb::Points& points = surface.points;
  for (const glb::Triangle& from : surface.triangles) {
    Model::Triangle& triangle = model.triangles.emplace_back();
    triangle.material = surface.material;
    Vector sum{};
    for (std::size_t i = 0; i < 3; ++i) {
      const std::uint32_t at = from[i];
      triangle.corners[i] = {points.positions[at], points.normals[at], colors[at], {coordinates[0][at], coordinates[1][at]}};
      sum = sum + points.positions[at];
    }
    triangle.center = sum * (1.0f / 3);
  }
}

// Triangles that are drawn together, and their place in the order of the game's own pieces
struct Group {
  std::size_t order = 0;
  std::vector<glb::Triangle> triangles;
};
constexpr std::size_t kNew = static_cast<std::size_t>(-1); // after all others

// Splits triangles in the middle of their longest side, again and again, until the groups are small.
void Split(const std::vector<Vector>& positions, std::span<glb::Triangle> triangles, std::vector<Group>& out) {
  constexpr std::size_t kMost = 128;
  if (triangles.size() <= kMost) {
    if (!triangles.empty())
      out.push_back({kNew, {triangles.begin(), triangles.end()}});
    return;
  }
  const auto sum = [&](const glb::Triangle& triangle, std::size_t axis) {
    return positions[triangle[0]][axis] + positions[triangle[1]][axis] + positions[triangle[2]][axis];
  };
  std::size_t longest = 0;
  float length = -1;
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const auto [low, high] = std::minmax_element(triangles.begin(), triangles.end(), [&](const auto& a, const auto& b) { return sum(a, axis) < sum(b, axis); });
    if (const float size = sum(*high, axis) - sum(*low, axis); size > length) {
      longest = axis;
      length = size;
    }
  }
  const std::size_t half = triangles.size() / 2;
  std::nth_element(triangles.begin(), triangles.begin() + static_cast<std::ptrdiff_t>(half), triangles.end(),
                   [&](const auto& a, const auto& b) { return sum(a, longest) < sum(b, longest); });
  Split(positions, triangles.first(half), out);
  Split(positions, triangles.subspan(half), out);
}

std::vector<Group> MakeGroups(const Surface& surface, const OriginalShape& own, const std::optional<std::size_t>& origin) {
  const auto& positions = surface.points.positions;
  std::map<std::size_t, std::vector<glb::Triangle>> known;
  std::vector<glb::Triangle> others;
  for (const glb::Triangle& triangle : surface.triangles) {
    const auto piece = origin ? own.FindPiece(*origin, {positions[triangle[0]], positions[triangle[1]], positions[triangle[2]]}) : std::nullopt;
    (piece ? known[*piece] : others).push_back(triangle);
  }
  std::vector<Group> out;
  for (auto& [piece, triangles] : known)
    out.push_back({piece, std::move(triangles)});
  Split(positions, others, out);
  return out;
}

// `orders`: gets the place of each new piece among the game's own.
void AddPieces(Model& model, const Surface& surface, const std::vector<Group>& groups, const std::array<std::vector<Pair>, 2>& coordinates,
               const std::vector<Color>& colors, std::vector<std::size_t>& orders) {
  const glb::Points& points = surface.points;
  std::vector<int> numbers; // of the points in the set
  std::size_t count = kMostNumbers;
  for (const Group& group : groups) {
    for (std::size_t next = 0; next < group.triangles.size();) {
      if (count + 3 > kMostNumbers) {
        model.vertices.emplace_back();
        numbers.assign(points.positions.size(), -1);
        count = 0;
      }
      Model::Vertices& set = model.vertices.back();
      std::vector<std::uint8_t> corners;
      std::size_t cornerCount = 0;
      for (; next < group.triangles.size() && count + 3 <= kMostNumbers && cornerCount + 3 <= kMostCorners; ++next)
        for (const std::uint32_t at : group.triangles[next]) {
          if (numbers[at] < 0) {
            numbers[at] = static_cast<int>(count++);
            for (std::size_t i = 0; i < 3; ++i) {
              PutFloat(set.positions, points.positions[at][i]);
              set.normals.push_back(static_cast<std::uint8_t>(static_cast<std::int8_t>(std::lround(points.normals[at][i] * 64)))); // 64 is 1
            }
            set.colors.insert(set.colors.end(), colors[at].begin(), colors[at].end());
            for (std::size_t which = 0; which < 2; ++which)
              for (const float value : coordinates[which][at])
                PutFloat(set.coordinates[which], value);
          }
          for (int i = 0; i < 5; ++i)
            Put16(corners, static_cast<std::size_t>(numbers[at]));
          ++cornerCount;
        }
      Model::Strips& strips = model.strips.emplace_back();
      strips.material = surface.material;
      strips.vertices = model.vertices.size() - 1;
      strips.commands.push_back(kTriangles | Model::kVertexFormat);
      Put16(strips.commands, cornerCount);
      strips.commands.insert(strips.commands.end(), corners.begin(), corners.end());
      orders.push_back(group.order);
    }
  }
}

// The corners of the box around everything that the model shows
std::pair<Vector, Vector> FindShapeBox(const Model& model) {
  if (model.strips.empty() && model.triangles.empty())
    return {model.low, model.high};
  std::pair<Vector, Vector> out = model.triangles.empty() ? std::pair(model.strips[0].low, model.strips[0].high) : std::pair(model.trianglesLow, model.trianglesHigh);
  for (const Model::Strips& strips : model.strips)
    for (std::size_t i = 0; i < 3; ++i) {
      out.first[i] = std::min(out.first[i], strips.low[i]);
      out.second[i] = std::max(out.second[i], strips.high[i]);
    }
  return out;
}

std::optional<GlbModel> LoadModel(std::span<const std::uint8_t> file, const Model& original, const std::string& name, const GlbPictures& pictures,
                                  std::string& error) {
  const auto document = glb::Document::Parse(file, error);
  if (!document)
    return std::nullopt;
  GlbModel out;
  Reader reader(*document, original, false, name, pictures, out.report);
  const OriginalShape own(original);
  std::vector<std::size_t> orders;
  for (const glb::MeshNode& node : reader.nodes.meshes) {
    for (const Surface& surface : reader.Read(node, node.place)) {
      if (HasTooMany(out.report.triangles, error))
        return std::nullopt;
      const auto coordinates = reader.ReadCoordinates(surface);
      std::vector<Color> colors = surface.points.colors;
      colors.resize(surface.points.positions.size(), {255, 255, 255, 255});
      if (const auto origin = reader.materials.origins[surface.material]) {
        // Blender writes white, or no list at all, if it has lost the colours or their opacity.
        const bool hasColor = std::any_of(colors.begin(), colors.end(), [](const Color& c) { return c[0] != 255 || c[1] != 255 || c[2] != 255; });
        const bool hasOpacity = std::any_of(colors.begin(), colors.end(), [](const Color& c) { return c[3] != 255; });
        for (std::size_t i = 0; i < colors.size() && !(hasColor && hasOpacity); ++i) {
          const Color color = own.Find(*origin, {surface.points.positions[i], surface.points.normals[i], {coordinates[0][i], coordinates[1][i]}, colors[i]}, hasColor);
          if (!hasColor)
            std::copy_n(color.begin(), 3, colors[i].begin());
          if (!hasOpacity)
            colors[i][3] = color[3];
        }
      }
      out.report.vertices += CountPoints(surface);
      const bool isTransparent = reader.materials.set.materials[surface.material].blending == MaterialSet::Blending::Transparent;
      const auto& origin = reader.materials.origins[surface.material];
      if (isTransparent && (!origin || own.IsSorted(*origin) || original.materials[*origin].blending != MaterialSet::Blending::Transparent))
        AddSorted(out.model, surface, coordinates, colors);
      else
        AddPieces(out.model, surface, MakeGroups(surface, own, origin), coordinates, colors, orders);
    }
  }
  if (out.report.triangles == 0) {
    error = "there is no mesh in the file";
    return std::nullopt;
  }
  reader.Finish(out.model, out.textures, true);
  Model& model = out.model;
  std::vector<std::size_t> numbers(orders.size());
  std::iota(numbers.begin(), numbers.end(), std::size_t{0});
  std::stable_sort(numbers.begin(), numbers.end(), [&](std::size_t a, std::size_t b) { return orders[a] < orders[b]; });
  std::vector<Model::Strips> strips;
  for (const std::size_t number : numbers)
    strips.push_back(std::move(model.strips[number]));
  model.strips = std::move(strips);
  model.MeasurePieces();
  // The box in the file of the game can be larger than what it shows. That distance stays, because levels end below their box.
  const auto [low, high] = FindShapeBox(model);
  const auto [ownLow, ownHigh] = FindShapeBox(original);
  for (std::size_t i = 0; i < 3; ++i) {
    model.low[i] = low[i] - std::max(ownLow[i] - original.low[i], 0.0f);
    model.high[i] = high[i] + std::max(original.high[i] - ownHigh[i], 0.0f);
  }
  return out;
}

// -- Characters ------------------------------------------------------------------------------------------------------------

// The three strongest bones of a point. The game's format has no place for more.
void Follow(Character::Vertex& vertex, const glb::Points& points, std::size_t at, const glb::Skin& skin) {
  std::vector<std::pair<float, std::uint16_t>> bones; // strength, bone
  if (!points.joints.empty() && !points.weights.empty())
    for (std::size_t i = 0; i < 4; ++i) {
      const std::uint32_t joint = points.joints[at][i];
      const float strength = points.weights[at][i];
      if (!(strength > 0) || joint >= skin.bones.size())
        continue;
      const auto same = std::find_if(bones.begin(), bones.end(), [&](const auto& one) { return one.second == skin.bones[joint]; });
      if (same == bones.end())
        bones.emplace_back(strength, skin.bones[joint]);
      else
        same->first += strength;
    }
  if (bones.empty())
    bones.emplace_back(1.0f, skin.bones.empty() ? std::uint16_t{0} : skin.bones[0]);
  std::stable_sort(bones.begin(), bones.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  bones.resize(std::min<std::size_t>(bones.size(), 3));
  float sum = 0;
  for (const auto& [strength, bone] : bones)
    sum += strength;
  for (std::size_t i = 0; i < bones.size(); ++i) {
    vertex.weights[i] = bones[i].first / sum;
    vertex.bones[i] = bones[i].second;
  }
  vertex.normalBone = vertex.bones[0];
}

// The game turns each normal with one bone, which is not always the strongest. glTF cannot say which, so the game's own points tell it.
class NormalBones {
public:
  explicit NormalBones(const Character& character) {
    float size = 0;
    for (std::size_t i = 0; i < 3; ++i)
      size = std::max(size, character.high[i] - character.low[i]);
    m_step = std::max(size / 8192, 1e-6f);
    for (const Character::Vertex& vertex : character.vertices)
      m_points.emplace(ToKey(vertex.position), &vertex);
  }

  void Restore(Character::Vertex& vertex) const {
    const Key key = ToKey(vertex.position);
    float best = 0.1f; // more than this is another normal
    for (std::int64_t i = 0; i < 27; ++i) {
      const auto [first, last] = m_points.equal_range({key[0] + i % 3 - 1, key[1] + i / 3 % 3 - 1, key[2] + i / 9 - 1});
      for (auto point = first; point != last; ++point) {
        const Character::Vertex& own = *point->second;
        const float distance = Length(own.normal - vertex.normal) + Length(own.position - vertex.position) / m_step * 0.01f;
        if (distance < best && HasBone(own, vertex.bones[0]) && HasBone(vertex, own.normalBone)) {
          best = distance;
          vertex.normalBone = own.normalBone;
        }
      }
    }
  }

private:
  using Key = std::array<std::int64_t, 3>;

  static bool HasBone(const Character::Vertex& vertex, std::uint16_t bone) {
    for (std::size_t i = 0; i < vertex.bones.size(); ++i)
      if (vertex.weights[i] > 0 && vertex.bones[i] == bone)
        return true;
    return false;
  }
  Key ToKey(const Vector& position) const {
    Key key;
    for (std::size_t i = 0; i < 3; ++i)
      key[i] = static_cast<std::int64_t>(std::floor(std::clamp(position[i] / m_step, -1e15f, 1e15f)));
    return key;
  }

  float m_step = 1;
  std::multimap<Key, const Character::Vertex*> m_points;
};

std::string Describe(const glb::Placement& placement) {
  std::string out;
  for (const float value : {static_cast<float>(placement.from), static_cast<float>(placement.to), placement.move[0], placement.move[1], placement.scale[0],
                            placement.scale[1], placement.turn})
    out += " " + std::to_string(value);
  return out;
}

// Which of the game's expressions each shape key of a mesh is: by its name, face_1 and so on, or else by its place.
std::vector<std::size_t> FindFaces(const Json& mesh, std::size_t count) {
  std::vector<std::size_t> out;
  const Json& names = Get(Get(mesh, "extras"), "targetNames");
  for (std::size_t i = 0; i < count; ++i) {
    const Json& name = Get(names, i);
    const std::string text = name.is_string() ? name.get<std::string>() : std::string();
    const std::string number = text.starts_with("face_") || text.starts_with("Face_") ? text.substr(5) : std::string();
    const bool isNumber = !number.empty() && number.size() <= 4 && std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; });
    out.push_back(isNumber && std::stoul(number) > 0 ? std::stoul(number) - 1 : i);
  }
  return out;
}

std::optional<GlbCharacter> LoadCharacter(std::span<const std::uint8_t> file, const Character& original, const ExpressionTargets* targets,
                                          const std::string& name, const GlbPictures& pictures, std::string& error) {
  const auto document = glb::Document::Parse(file, error);
  if (!document)
    return std::nullopt;
  GlbCharacter out;
  std::vector<std::string>& warnings = out.report.warnings;
  Reader reader(*document, original, true, name, pictures, out.report);
  Character& character = out.character;
  character.bones = original.bones;
  if (targets)
    out.targets.emplace().targets.resize(targets->targets.size());

  const glb::Skeleton skeleton(*document, reader.nodes, original, NameBones(name, original.bones.size()));
  std::map<std::size_t, std::optional<glb::Skin>> skins;
  std::string skinError;
  const auto getSkin = [&](std::size_t number) -> const glb::Skin* {
    const auto [place, isNew] = skins.try_emplace(number);
    if (isNew)
      place->second = skeleton.ReadSkin(number, warnings, skinError);
    return place->second ? &*place->second : nullptr;
  };
  const bool hasSkin = std::any_of(reader.nodes.meshes.begin(), reader.nodes.meshes.end(), [](const auto& node) { return node.skin.has_value(); });
  if (!hasSkin)
    warnings.push_back("The mesh follows no skeleton, so all of it moves with one bone. In Blender, parent it to the armature and export both.");

  const NormalBones normalBones(original);
  // Points that several materials share are there only once.
  std::map<std::tuple<std::size_t, std::string>, std::size_t> known;
  bool hasTooManyPoints = false, hasUnknownFaces = false;
  for (std::size_t number = 0; number < reader.nodes.meshes.size(); ++number) {
    const glb::MeshNode& node = reader.nodes.meshes[number];
    glb::Skin skin;
    if (node.skin) {
      const glb::Skin* found = getSkin(*node.skin);
      if (!found) {
        error = skinError;
        return std::nullopt;
      }
      skin = *found;
    } else {
      const auto place = skeleton.Place(node, getSkin);
      if (hasSkin && !place) {
        warnings.push_back("The mesh " + node.name + " is not part of the character: it hangs on no bone. It is left out.");
        continue;
      }
      skin = place.value_or(glb::Skin{{0}, glb::Multiply(glb::kHalfTurn, node.place)});
    }
    const Json& mesh = Get(Get(document->json, "meshes"), node.mesh);
    const auto surfaces = reader.Read(node, skin.toGame, [&](const Json& primitive, Surface& surface) {
      const glb::Points& points = surface.points;
      const auto [place, isNew] = known.try_emplace({number, Get(primitive, "attributes").dump() + Describe(reader.materials.placements[surface.material])}, character.vertices.size());
      if (!isNew) {
        for (glb::Triangle& triangle : surface.triangles)
          for (std::uint32_t& corner : triangle)
            corner += static_cast<std::uint32_t>(place->second);
        return true;
      }
      const std::size_t first = place->second;
      if (first + points.positions.size() > kMostGlbVertices) {
        hasTooManyPoints = true;
        return false;
      }
      const auto coordinates = reader.ReadCoordinates(surface);
      for (std::size_t i = 0; i < points.positions.size(); ++i) {
        Character::Vertex& vertex = character.vertices.emplace_back();
        vertex.position = points.positions[i];
        vertex.normal = points.normals[i];
        Follow(vertex, points, i, skin);
        normalBones.Restore(vertex);
        character.coordinates.push_back(coordinates[reader.materials.placements[surface.material].to][i]);
      }
      const Json& changes = Get(primitive, "targets");
      const auto faces = FindFaces(mesh, changes.is_array() ? changes.size() : 0);
      for (std::size_t i = 0; i < faces.size(); ++i) {
        if (!out.targets || faces[i] >= out.targets->targets.size()) {
          hasUnknownFaces = true;
          continue;
        }
        const auto moves = document->ReadFloats(GetIndex(changes[i], "POSITION"), 3);
        for (std::size_t at = 0; moves && moves->size() == points.positions.size() * 3 && at < points.positions.size(); ++at) {
          const Vector move = glb::TurnVector(skin.toGame, {(*moves)[at * 3], (*moves)[at * 3 + 1], (*moves)[at * 3 + 2]});
          if (Dot(move, move) > 1e-10f)
            out.targets->targets[faces[i]].push_back({static_cast<std::uint32_t>(first + at), move});
        }
      }
      for (glb::Triangle& triangle : surface.triangles)
        for (std::uint32_t& corner : triangle)
          corner += static_cast<std::uint32_t>(first);
      return true;
    });
    if (hasTooManyPoints) {
      error = "the character has more than " + std::to_string(kMostGlbVertices) + " points; use Decimate in Blender, or a simpler model";
      return std::nullopt;
    }
    if (HasTooMany(out.report.triangles, error))
      return std::nullopt;
    for (const Surface& surface : surfaces)
      for (std::size_t next = 0; next < surface.triangles.size();) {
        const std::size_t end = std::min(surface.triangles.size(), next + kMostCorners / 3);
        Character::Piece& piece = character.pieces.emplace_back();
        piece.material = surface.material;
        piece.commands.push_back(kTriangles | Character::kVertexFormat);
        Put16(piece.commands, (end - next) * 3);
        for (; next < end; ++next)
          for (const std::uint32_t corner : surface.triangles[next])
            for (int i = 0; i < 3; ++i) // position, normal, texture coordinates
              Put16(piece.commands, corner);
      }
  }
  if (character.pieces.empty()) {
    error = "there is no mesh in the file";
    return std::nullopt;
  }
  if (hasUnknownFaces)
    warnings.push_back(targets ? "Some shape keys are left out: the game's own model has only " + std::to_string(targets->targets.size()) + "."
                               : "The shape keys are left out: the face of this character does not move in the game.");
  if (targets && !targets->targets.empty() && std::all_of(out.targets->targets.begin(), out.targets->targets.end(), [](const auto& moves) { return moves.empty(); }))
    warnings.push_back("The face will not move: the file has no shape keys face_1 to face_" + std::to_string(targets->targets.size()) + ".");
  out.report.vertices = character.vertices.size();
  reader.Finish(character, out.textures, false);
  character.low = character.high = character.vertices[0].position;
  for (const Character::Vertex& vertex : character.vertices)
    for (std::size_t i = 0; i < 3; ++i) {
      character.low[i] = std::min(character.low[i], vertex.position[i]);
      character.high[i] = std::max(character.high[i], vertex.position[i]);
    }
  return out;
}

} // namespace

std::optional<GlbModel> LoadGlbModel(std::span<const std::uint8_t> file, const Model& original, const std::string& name, const GlbPictures& pictures,
                                     std::string& error) {
  return Guard<GlbModel>(error, [&] { return LoadModel(file, original, name, pictures, error); });
}

std::optional<GlbCharacter> LoadGlbCharacter(std::span<const std::uint8_t> file, const Character& original, const ExpressionTargets* targets,
                                             const std::string& name, const GlbPictures& pictures, std::string& error) {
  return Guard<GlbCharacter>(error, [&] { return LoadCharacter(file, original, targets, name, pictures, error); });
}

} // namespace vexxed
