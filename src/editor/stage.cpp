#include "stage.hpp"

#include "path_edit.hpp"

#include "animation/pose.hpp"
#include "collision/solid_world.hpp" // Invert
#include "files/animation.hpp"
#include "files/compiled_text.hpp"
#include "files/paths.hpp"
#include "files/tree_archive.hpp"
#include "tools/triangles.hpp"
#include "video/character.hpp"
#include "video/lights.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace vexxed::editor {
namespace {

constexpr float kFarthest = 1e30f;
constexpr char kLevelFile[] = "editor.atr", kListFile[] = "editor.ati"; // no file of the disc has these names

template <std::size_t N, class Add>
void AddStrips(const std::vector<std::uint8_t>& commands, const Add& add) {
  for (const auto& triangle : ReadTriangles<std::array<std::uint16_t, N>>(commands))
    add(triangle[0][0], triangle[1][0], triangle[2][0]);
}

bool HasStoredLight(const Model& model) {
  return std::any_of(model.materials.begin(), model.materials.end(), [](const auto& material) {
    return std::any_of(material.layers.begin(), material.layers.end(), [](const auto& layer) { return layer.kind == Model::Layer::kLight; });
  });
}

void Widen(Vector& low, Vector& high, const Vector& point) {
  for (std::size_t i = 0; i < 3; ++i) {
    low[i] = std::min(low[i], point[i]);
    high[i] = std::max(high[i], point[i]);
  }
}

constexpr Vector kLowest{kFarthest, kFarthest, kFarthest}, kHighest{-kFarthest, -kFarthest, -kFarthest};

} // namespace

std::optional<std::vector<std::uint8_t>> Stage::Read(const std::string& name, std::string& error) {
  const auto [found, isNew] = m_texts.try_emplace(name);
  if (isNew)
    found->second = m_files.Read(name, error);
  if (!found->second && error.empty())
    error = "There is no such file on the disc: " + name;
  return found->second;
}

Level::ReadFile Stage::ReadAlone(const TextNode& node) {
  TextNode level;
  level.head = 0x40 | TextNode::kNamedGroup;
  level.name = "ACTOR";
  level.parts = {TextNode::Words("ACTORINSTANCES", kListFile, 1)};
  return [this, levelFile = TextDocument{"atr", {std::move(level)}}.Write(), listFile = TextDocument{"ati", {node}}.Write()](const std::string& name, std::string& problem) {
    return name == kLevelFile ? std::optional(levelFile) : name == kListFile ? std::optional(listFile) : Read(name, problem);
  };
}

std::optional<Level> Stage::Place(const TextNode& node, std::string& error) { return Level::Load(kLevelFile, ReadAlone(node), error); }

std::vector<std::pair<std::string, Matrix>> Stage::EffectsOf(const std::string& type) {
  std::string ignored;
  std::vector<std::pair<std::string, Matrix>> out;
  const auto level = LinkedLevel::Load(kLevelFile, ReadAlone(NewObject(type, "", {})), ignored);
  if (!level)
    return out;
  for (const EffectStart& start : SetupEffects(*level)) {
    if (start.conditions.empty() && start.target < level->objects.size())
      out.emplace_back(start.file, PlaceEffect(start, *level));
  }
  return out;
}

std::size_t Stage::AddMesh(Mesh mesh) {
  mesh.low = kLowest;
  mesh.high = kHighest;
  for (const Vector& point : mesh.points)
    Widen(mesh.low, mesh.high, point);
  if (mesh.points.empty())
    mesh.low = mesh.high = {};
  for (std::size_t i = 0; i < mesh.faces.size(); ++i) {
    if (i % kGroup == 0)
      mesh.groups.push_back({kLowest, kHighest});
    for (const std::uint32_t corner : mesh.faces[i].corners)
      Widen(mesh.groups.back()[0], mesh.groups.back()[1], mesh.points[corner]);
  }
  m_meshes.push_back(std::move(mesh));
  return m_meshes.size() - 1;
}

std::optional<std::size_t> Stage::LoadMesh(const Level::Object& object, std::string& error) {
  const auto data = m_files.Read(object.model, error);
  if (!data)
    return std::nullopt;
  Mesh mesh;
  const auto add = [&](std::size_t first, bool isTwoSided) {
    return [&mesh, first, isTwoSided](std::size_t a, std::size_t b, std::size_t c) {
      mesh.faces.push_back({{static_cast<std::uint32_t>(first + a), static_cast<std::uint32_t>(first + b), static_cast<std::uint32_t>(first + c)}, isTwoSided});
    };
  };
  if (Model::HasSkeleton(*data)) {
    auto loaded = LoadSkinnedModel(m_files, object.model, m_textures, error);
    if (!loaded)
      return std::nullopt;
    PlacedCharacter placed{std::move(loaded->character), {}, std::move(loaded->textures), {}};
    placed.Rest();
    if (!object.animation.empty()) {
      std::string ignored;
      const auto file = m_files.Read(object.animation, ignored);
      const auto animation = file ? Animation::Parse(*file, ignored) : std::nullopt;
      if (animation && animation->bones == placed.character.bones.size())
        placed.Move(PoseBones(placed.character, *animation, 0));
    }
    for (const auto& vertex : placed.vertices)
      mesh.points.push_back(vertex.position);
    for (const auto& piece : placed.character.pieces)
      AddStrips<3>(piece.commands, add(0, true));
    mesh.isCharacter = true;
    mesh.number = m_characters.size();
    m_characters.push_back(std::move(placed));
    return AddMesh(std::move(mesh));
  }
  auto loaded = LoadFixedModel(m_files, object.model, m_textures, error);
  if (!loaded)
    return std::nullopt;
  const Model& model = loaded->model;
  std::vector<std::size_t> firsts;
  for (const auto& vertices : model.vertices) {
    firsts.push_back(mesh.points.size());
    for (std::size_t i = 0; i < vertices.Count(); ++i)
      mesh.points.push_back(vertices.Position(i));
  }
  for (const auto& strips : model.strips)
    AddStrips<5>(strips.commands, add(firsts[strips.vertices], model.materials[strips.material].twoSided));
  for (const auto& triangle : model.triangles) {
    const std::size_t first = mesh.points.size();
    for (const auto& corner : triangle.corners)
      mesh.points.push_back(corner.position);
    add(first, true)(0, 1, 2);
  }
  mesh.number = m_models.size();
  const LitKind lit = HasStoredLight(model) ? LitKind::World : LitKind::Object;
  m_models.push_back(PlacedModel{std::move(loaded->model), std::move(loaded->textures), {}, {}, true, lit});
  return AddMesh(std::move(mesh));
}

std::optional<std::size_t> Stage::FindMesh(const Level::Object& object) {
  const auto [found, isNew] = m_known.try_emplace(object.model + "|" + object.animation);
  if (isNew) {
    std::string error;
    found->second = LoadMesh(object, error);
    if (!found->second)
      m_warnings.push_back("Without " + object.model + ": " + error);
    m_arranged.reset();
  }
  return found->second;
}

std::array<Vector, 8> Stage::Corners(const Piece& piece) const {
  const Mesh& mesh = m_meshes[piece.mesh];
  std::array<Vector, 8> out;
  for (std::size_t i = 0; i < 8; ++i)
    out[i] = Transform(piece.place, {i & 1 ? mesh.high[0] : mesh.low[0], i & 2 ? mesh.high[1] : mesh.low[1], i & 4 ? mesh.high[2] : mesh.low[2]});
  return out;
}

std::vector<std::array<Vector, 3>> Stage::TrianglesOf(const Thing& thing) const {
  std::vector<std::array<Vector, 3>> out;
  for (const Piece& piece : thing.pieces) {
    if (piece.isHidden)
      continue;
    const Mesh& mesh = m_meshes[piece.mesh];
    for (const Face& face : mesh.faces)
      out.push_back({Transform(piece.place, mesh.points[face.corners[0]]), Transform(piece.place, mesh.points[face.corners[1]]), Transform(piece.place, mesh.points[face.corners[2]])});
  }
  return out;
}

void Stage::Measure(Thing& thing) const {
  constexpr float kMarker = 0.4f;
  thing.low = thing.high = thing.place;
  for (std::size_t i = 0; i < 3 && thing.IsMarker(); ++i) {
    thing.low[i] -= kMarker;
    thing.high[i] += kMarker;
  }
  if (thing.IsMarker())
    return;
  thing.low = kLowest;
  thing.high = kHighest;
  for (const Piece& piece : thing.pieces)
    for (const Vector& corner : Corners(piece))
      Widen(thing.low, thing.high, corner);
}

// The same rules as in LevelLinks::SetUp of game/level_links.cpp
Stage::Shape Stage::ShapeOf(const std::string& type) {
  const auto [found, isNew] = m_shapes.try_emplace(type, Shape::None);
  std::string error;
  const auto data = isNew ? Read(type, error) : std::nullopt;
  const auto file = data ? TextDocument::Read(*data, error) : std::nullopt;
  if (file && !file->parts.empty()) {
    const TextNode* const part = file->parts.front().Find("actor_code");
    const std::string code = part ? part->Text() : "";
    found->second = code == "BoxRegion" || code == "SplitRegion" ? Shape::Box : code == "SphereRegion" ? Shape::Ball :
                    code == "CylinderRegion" ? Shape::Cylinder : Shape::None;
  }
  return found->second;
}

// Points on the curve, as the game follows it
static std::vector<Vector> WayOf(const TextNode& path, const LevelPath* curve) {
  std::vector<Vector> points = PointsOf(path), out;
  if (!curve || points.size() < 2)
    return points;
  constexpr int kSteps = 10;
  for (const LevelPath::Part& part : curve->Parts()) {
    if (part.IsWaiting() || part.end <= part.begin)
      continue;
    for (int i = 0; i <= kSteps; ++i)
      out.push_back(curve->Position(part.begin + (part.end - part.begin) * std::min(static_cast<float>(i) / kSteps, 0.999f)));
  }
  return out.empty() ? points : out;
}

Stage::Thing Stage::Make(const NodePtr& node) {
  Thing thing;
  thing.node = node;
  if (IsPath(*node)) {
    thing.kind = Kind::Path;
    const auto points = PointsOf(*node);
    thing.place = points.empty() ? Vector{} : points.front();
    if (auto curve = CurveOf(*node))
      thing.curve = std::make_shared<const LevelPath>(std::move(*curve));
    thing.way = WayOf(*node, thing.curve.get());
  } else {
    thing.kind = KindOf(TypeOf(*node));
    thing.place = VectorOf(*node, "pos");
    thing.shape = ShapeOf(TypeOf(*node));
    thing.shapePlace = PlaceObject(thing.place, VectorOf(*node, "rot"), VectorOf(*node, "scale", {1, 1, 1}));
    std::string error;
    if (const auto level = Place(*node, error)) {
      for (const auto* const objects : {&level->objects, &level->laterObjects}) {
        for (const Level::Object& object : *objects) {
          if (const auto mesh = FindMesh(object); mesh && !m_meshes[*mesh].points.empty())
            thing.pieces.push_back({*mesh, object.place, objects == &level->laterObjects});
        }
      }
    }
  }
  Measure(thing);
  return thing;
}

void Stage::MeasureGround() {
  m_low = kLowest;
  m_high = kHighest;
  for (const Piece& piece : m_ground)
    for (const Vector& corner : Corners(piece))
      Widen(m_low, m_high, corner);
}

void Stage::PlaceGround(const Matrix& place) {
  for (Piece& piece : m_ground)
    piece.place = place;
  for (PlacedModel& paint : m_paint)
    paint.places = {place};
  MeasureGround();
  m_arranged.reset();
}

void Stage::SetPaint(Model model) {
  constexpr float kOpacity = 0.7f;
  m_paint.clear();
  if (model.strips.empty() || m_ground.empty())
    return;
  m_paint.push_back(PlacedModel{std::move(model), {}, {m_ground.front().place}, {kOpacity}, false, LitKind::None});
}

bool Stage::Load(const std::string& level, const LevelDocument& document, std::string& error, const Ground* own) {
  if (own) {
    for (const std::string& name : own->models) {
      Level::Object model;
      model.model = name;
      const auto mesh = FindMesh(model);
      if (!mesh) {
        error = m_warnings.back();
        return false;
      }
      m_ground.push_back({*mesh, own->place});
    }
    Follow(document);
    MeasureGround();
    return true;
  }
  // The level without its objects: only the ground is left.
  const auto ground = Level::Load(level, [&](const std::string& name, std::string& problem) {
    return name.ends_with(".ati") ? std::optional(TextDocument{"ati", {}}.Write()) : Read(name, problem);
  }, error);
  if (!ground)
    return false;
  for (const Level::Object& object : ground->objects) {
    if (const auto mesh = FindMesh(object))
      m_ground.push_back({*mesh, object.place});
  }
  Follow(document);

  MeasureGround();
  if (m_low[0] > m_high[0]) {
    for (const auto& [key, thing] : m_things)
      Widen(m_low, m_high, thing.place);
  }
  if (m_low[0] > m_high[0])
    m_low = m_high = {};
  std::string ignored;
  if (const auto all = Level::Load(level, [&](const std::string& name, std::string& problem) { return Read(name, problem); }, ignored))
    m_start = all->start;
  return true;
}

void Stage::Follow(const LevelDocument& document) {
  std::map<Key, Thing> things;
  for (const Entry& entry : document.All()) {
    if (!IsObject(*entry.node) && !IsPath(*entry.node))
      continue;
    const auto old = m_things.find(entry.key);
    if (old != m_things.end() && old->second.node == entry.node)
      things.emplace_hint(things.end(), entry.key, std::move(old->second));
    else
      things.emplace(entry.key, Make(entry.node));
  }
  m_things = std::move(things);
  GiveTitles();
  m_arranged.reset();
}

void Stage::Forget(const std::string& type) {
  ++m_versions[type];
  m_texts.erase(type);
  m_shapes.erase(type);
  m_samples.erase(type);
  const std::string stem = type.substr(0, type.size() - 4) + ".";
  std::erase_if(m_known, [&](const auto& one) { return one.first.starts_with(stem); });
  std::erase_if(m_things, [&](const auto& one) { return IsObject(*one.second.node) && TypeOf(*one.second.node) == type; });
}

unsigned Stage::VersionOf(const std::string& type) const {
  const auto found = m_versions.find(type);
  return found == m_versions.end() ? 0 : found->second;
}

void Stage::SetShifts(std::map<Key, Vector> shifts) {
  if (shifts == m_shifts)
    return;
  m_shifts = std::move(shifts);
  m_arranged.reset();
}

void Stage::GiveTitles() {
  std::map<std::string, std::pair<int, int>> counts; // of each name: how many have it, and how many of them have got their number
  for (auto& [key, thing] : m_things) {
    thing.title = NameOf(*thing.node);
    if (thing.title.empty())
      thing.title = thing.kind == Kind::Path ? "path" : LabelOf(TypeOf(*thing.node));
    ++counts[CleanFileName(thing.title)].first;
  }
  for (auto& [key, thing] : m_things) {
    auto& [all, given] = counts[CleanFileName(thing.title)];
    if (all < 2)
      continue;
    const std::string number = std::to_string(++given);
    // "widget1" can also be there more than once.
    thing.title += thing.title.back() >= '0' && thing.title.back() <= '9' ? " (" + number + ")" : " " + number;
  }
}

const Stage::Thing* Stage::Find(Key key) const {
  const auto found = m_things.find(key);
  return found == m_things.end() ? nullptr : &found->second;
}

std::optional<Stage::Pointed> Stage::PointAt(const Ray& ray, bool hidden, const std::vector<Key>& except) const {
  float nearest = kFarthest;
  std::optional<Pointed> out;
  const auto meet = [&](const Piece& piece, std::optional<Key> key) {
    const auto back = Invert(piece.place);
    if (!back)
      return;
    // The direction keeps the size that it gets, so that the distances are still those in the level.
    const Ray inside{Transform(*back, ray.from), Rotate(*back, ray.along)};
    const Mesh& mesh = m_meshes[piece.mesh];
    if (!HitsBox(inside, mesh.low, mesh.high, nearest))
      return;
    using namespace vector_math;
    for (std::size_t i = 0; i < mesh.faces.size(); ++i) {
      if (i % kGroup == 0 && !HitsBox(inside, mesh.groups[i / kGroup][0], mesh.groups[i / kGroup][1], nearest)) {
        i += kGroup - 1;
        continue;
      }
      const Face& face = mesh.faces[i];
      const Vector &a = mesh.points[face.corners[0]], &b = mesh.points[face.corners[1]], &c = mesh.points[face.corners[2]];
      const auto distance = HitTriangle(inside, a, b, c);
      if (!distance || *distance >= nearest)
        continue;
      if (!face.isTwoSided && Dot(inside.along, Cross(b - a, c - a)) > 0) // its back is never drawn
        continue;
      nearest = *distance;
      out = {nearest, key};
    }
  };
  for (const Piece& piece : m_ground)
    meet(piece, std::nullopt);
  for (const auto& [key, thing] : m_things) {
    if (thing.kind == Kind::Trigger || std::find(except.begin(), except.end(), key) != except.end())
      continue;
    for (const Piece& piece : thing.pieces) {
      if (hidden || !piece.isHidden)
        meet(piece, key);
    }
  }
  return out;
}

std::optional<Stage::GroundPoint> Stage::HitGround(const Ray& ray) const {
  using namespace vector_math;
  std::optional<GroundPoint> out;
  std::vector<Piece> pieces = m_ground;
  for (const auto& [key, thing] : m_things)
    if (thing.kind == Kind::Own)
      std::copy_if(thing.pieces.begin(), thing.pieces.end(), std::back_inserter(pieces), [](const Piece& piece) { return !piece.isHidden; });
  for (const Piece& piece : pieces) {
    const auto back = Invert(piece.place);
    if (!back)
      continue;
    const Ray inside{Transform(*back, ray.from), Rotate(*back, ray.along)};
    const Mesh& mesh = m_meshes[piece.mesh];
    const auto farthest = [&] { return out ? out->distance : kFarthest; };
    if (!HitsBox(inside, mesh.low, mesh.high, farthest()))
      continue;
    for (std::size_t i = 0; i < mesh.faces.size(); ++i) {
      if (i % kGroup == 0 && !HitsBox(inside, mesh.groups[i / kGroup][0], mesh.groups[i / kGroup][1], farthest())) {
        i += kGroup - 1;
        continue;
      }
      const Vector &a = mesh.points[mesh.faces[i].corners[0]], &b = mesh.points[mesh.faces[i].corners[1]], &c = mesh.points[mesh.faces[i].corners[2]];
      if (const auto distance = HitTriangle(inside, a, b, c); distance && *distance < farthest())
        out = {*distance, Dot(inside.along, Cross(b - a, c - a)) > 0};
    }
  }
  return out;
}

void Stage::Arrange(bool hidden) {
  constexpr float kSeenThrough = 0.45f;
  for (auto& model : m_models) {
    model.places.clear();
    model.opacities.clear();
  }
  for (auto& character : m_characters) {
    character.places.clear();
    character.opacities.clear();
  }
  const auto put = [&](const Piece& piece, const Vector& shift = {}) {
    const Mesh& mesh = m_meshes[piece.mesh];
    auto& places = mesh.isCharacter ? m_characters[mesh.number].places : m_models[mesh.number].places;
    auto& opacities = mesh.isCharacter ? m_characters[mesh.number].opacities : m_models[mesh.number].opacities;
    places.push_back(piece.place);
    for (std::size_t row = 0; row < 3; ++row)
      places.back()[row][3] += shift[row];
    opacities.push_back(piece.isHidden ? kSeenThrough : 1);
  };
  for (const Piece& piece : m_ground)
    put(piece);
  for (const auto& [key, thing] : m_things) {
    const auto shift = m_shifts.find(key);
    for (const Piece& piece : thing.pieces) {
      if (!piece.isHidden || (hidden && thing.kind != Kind::Trigger)) // triggers are boxes, which the view draws as lines
        put(piece, shift == m_shifts.end() ? Vector{} : shift->second);
    }
  }
  m_arranged = hidden;
}

static void ToMtx(const Matrix& from, Mtx to) {
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(from[row].data(), 4, to[row]);
}

void Stage::Draw(const Matrix& view, float seconds, bool hidden) {
  if (m_arranged != hidden)
    Arrange(hidden);
  Mtx camera;
  ToMtx(view, camera);
  SetLamp();
  DrawModels(m_models, m_characters, camera, seconds);
  if (showsPaint && !m_paint.empty())
    DrawModels(m_paint, {}, camera, seconds);
}

std::optional<Stage::Sample> Stage::SampleOf(const std::string& type) {
  const auto [found, isNew] = m_samples.try_emplace(type);
  if (isNew) {
    Thing thing = Make(std::make_shared<const TextNode>(NewObject(type, "", {})));
    if (!thing.IsMarker()) {
      const Mesh& mesh = m_meshes[thing.pieces.front().mesh];
      found->second = Sample{thing.pieces.front().mesh, mesh.low, mesh.high};
    }
  }
  return found->second;
}

void Stage::DrawSample(const Sample& sample, const Matrix& view, float seconds) const {
  const Mesh& mesh = m_meshes[sample.mesh];
  if (mesh.isCharacter) {
    const PlacedCharacter& one = m_characters[mesh.number];
    DrawCharacter(one.character, one.vertices, one.textures, view, seconds);
  } else {
    DrawModel(m_models[mesh.number].model, m_models[mesh.number].textures, view, seconds);
  }
}

std::size_t Stage::Triangles() const {
  std::size_t out = 0;
  for (const Piece& piece : m_ground)
    out += m_meshes[piece.mesh].faces.size();
  for (const auto& [key, thing] : m_things)
    for (const Piece& piece : thing.pieces)
      out += m_meshes[piece.mesh].faces.size();
  return out;
}

} // namespace vexxed::editor
