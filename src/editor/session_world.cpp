// The worlds of the player's own: how the editor loads their maps, follows their changes and builds their files.
#include "session.hpp"

#include "world_objects.hpp"

#include "collision/solid_model.hpp"
#include "collision/solid_world.hpp" // Invert
#include "files/links.hpp" // SameName
#include "files/mods.hpp"
#include "files/tree_archive.hpp"
#include "video/model.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <system_error>
#include <utility>

namespace vexxed::editor {

using namespace vector_math;
namespace fs = std::filesystem;

namespace {

struct Maps {
  std::shared_ptr<const MapFile> map, solid;
  std::string lost; // the one that is not there or cannot be used
};
Maps OpenMaps(const World& world, const fs::path& beside, std::string& error) {
  Maps out;
  for (const auto& [name, file] : {std::pair(&world.map, &out.map), std::pair(&world.solid, &out.solid)}) {
    if (name->empty())
      continue;
    *file = MapFile::Open(FindMapFile(*name, beside), error);
    if (!*file) {
      error = "The map " + *name + " cannot be used: " + error;
      out.lost = *name;
      return out;
    }
  }
  return out;
}

// What is painted, a little in front of the ground
Model PaintedModel(const MapFile& map, const std::vector<Surface>& surfaces, float scale) {
  constexpr float kInFront = 0.03f; // meters
  CollisionMesh mesh;
  std::vector<std::array<std::uint8_t, 3>> colors;
  for (std::size_t i = 0; i < map.faces.size(); ++i) {
    if (surfaces[i] == Surface::Plain)
      continue;
    const auto& corners = map.faces[i].corners;
    const Vector normal = Direction(Cross(corners[1] - corners[0], corners[2] - corners[0]), {});
    const auto first = static_cast<std::uint32_t>(mesh.corners.size());
    for (const Vector& corner : corners)
      mesh.corners.push_back(corner + normal * (kInFront / scale));
    mesh.faces.push_back({{first, first + 1, first + 2}, normal, 0});
    colors.push_back(InfoOf(surfaces[i]).color);
  }
  return mesh.faces.empty() ? Model{} : MakeVisible(mesh, colors);
}

} // namespace

void Session::LoadWorld(GameFiles& files, const fs::path& folder, const fs::path& beside, const LevelDocument& document, Loaded& out) {
  const auto key = FindWorld(document);
  const auto world = key ? World::Read(*document.Find(*key)) : std::nullopt;
  if (!world) {
    out.error = "its settings are damaged";
    return;
  }
  auto maps = OpenMaps(*world, beside, out.error);
  out.lostMap = maps.lost;
  if (!maps.lost.empty())
    return;
  out.ground.map = maps.map;
  out.ground.solid = maps.solid;
  out.ground.marks = MarksOf(out.ground.Solid());
  out.ground.neighbors = std::make_shared<const Neighbors>(out.ground.Solid());
  Stage::Ground own{{}, world->Place()};
  const auto models = BuildModels(out.level, *maps.map, kNoChange, world->clear, own.models, out.error);
  if (!models)
    return;
  for (const auto& [name, contents] : *models) {
    std::string path = name;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!WriteWholeFile(folder / TextToPath(path), contents, out.error))
      return;
  }
  for (const auto& [part, model] : OwnModelsOf(document))
    if (std::string problem; !ShowOwn(model, folder, beside, problem))
      std::fprintf(stderr, "WARNING: The model %s cannot be shown: %s\n", model.name.c_str(), problem.c_str());
  out.stage = std::make_unique<Stage>(files);
  if (!out.stage->Load(out.level, document, out.error, &own))
    out.stage.reset();
}

LevelDocument Session::MakeWorld(GameFiles& files, const std::string& path, const MapFile& map, const std::string& sky) {
  LevelDocument out = EmptyLevel();
  World world;
  world.title = PathToText(TextToPath(path).stem());
  world.map = path;
  world.scale = GuessScale(map);
  out.Add(world.Write(), "");
  out.Add(NewWorldObject(kVexx, "Vexx", FindFloor(map, world) + Vector{0, kVexxMiddle, 0}), "");
  std::string ignored;
  if (const auto from = sky.empty() ? std::nullopt : ReadLevel(files, sky, ignored)) {
    CopySky(out, from->document, 0);
    CopyMusic(out, from->document, 0);
  }
  out.Restore(out.All()); // without the steps to undo: the world begins like this
  return out;
}

void Session::NewWorld(const fs::path& map) {
  if (IsBusy() || !m_files)
    return;
  std::error_code problem;
  const fs::path whole = fs::absolute(map, problem);
  const std::string path = PathToText(problem ? map : whole), title = PathToText(map.stem());
  std::string level = WorldName(title);
  for (int i = 2; m_project.levels.contains(level); ++i)
    level = WorldName(title + " " + std::to_string(i));
  // The sky of the first world, until the player chooses another one
  constexpr char kUsual[] = "data\\levels\\world1\\split\\ac1\\ac1.atr";
  const bool hasUsual = std::any_of(m_levels.begin(), m_levels.end(), [&](const LevelEntry& one) { return one.file == kUsual; });
  const std::string sky = hasUsual ? kUsual : m_levels.empty() ? "" : m_levels.front().file;
  m_selected.clear();
  point.reset();
  m_busyWith = "Reading the map";
  m_files->SetModFolders({m_folder / kModelFolder});
  m_loading = std::async(std::launch::async, [files = m_files.get(), folder = m_folder / kModelFolder, path, level, sky] {
    Loaded out;
    out.level = level;
    const auto file = MapFile::Open(TextToPath(path), out.error);
    if (!file)
      return out;
    LevelDocument document = MakeWorld(*files, path, *file, sky);
    LoadWorld(*files, folder, {}, document, out);
    if (out.stage)
      out.edited = EditedLevel{level.substr(0, level.size() - 4) + ".ati", std::move(document)};
    return out;
  });
}

void Session::FollowWorld() {
  const LevelDocument& document = *Document();
  const auto key = FindWorld(document);
  const NodePtr node = key ? document.Find(*key) : nullptr;
  if (!node || node == m_worldNode)
    return;
  const bool isFirst = m_worldNode == nullptr;
  m_worldNode = node;
  const auto world = World::Read(*node);
  if (!world)
    return;
  const World before = std::exchange(m_world, *world);
  if (!isFirst && (before.map != m_world.map || before.solid != m_world.solid || before.clear != m_world.clear))
    return OpenLevel(m_project.openLevel); // another map, also after an undo
  m_stage->PlaceGround(m_world.Place());
  if (isFirst || before.paint != m_world.paint || before.scale != m_world.scale) {
    m_ground.surfaces = SurfacesOf(m_world.paint, m_ground.marks);
    m_stage->SetPaint(PaintedModel(m_ground.Solid(), m_ground.surfaces, m_world.scale));
  }
}

void Session::ChangeWorld(const World& world, const std::string& label, unsigned gesture) {
  if (LevelDocument* const document = Document())
    if (const auto key = FindWorld(*document))
      document->Replace({{*key, std::make_shared<const TextNode>([&] {
        TextNode node = world.Write();
        node.parts.insert(node.parts.begin(), TextNode::Whole("ID", IdOf(*document->Find(*key)), 1));
        return node;
      }())}}, label, gesture);
}

void Session::MoveWorld(const World& world, bool withObjects, const std::string& label, unsigned gesture) {
  LevelDocument* const document = Document();
  const auto back = Invert(m_world.Place());
  if (!document || !back)
    return;
  const Matrix change = Multiply(world.Place(), *back);
  const float turn = world.turn[1] - m_world.turn[1];
  ChangeWorld(world, label, gesture);
  if (!withObjects)
    return;
  Entries changed;
  for (const Entry& entry : document->All()) {
    if (IsObject(*entry.node)) {
      const std::string type = TypeOf(*entry.node);
      if (type.starts_with("data\\actors\\atmosphere_sky\\") || type.starts_with("data\\actors\\lights\\") || type == kDeity)
        continue; // they are not at a place in the map
    } else if (!IsPath(*entry.node)) {
      continue;
    }
    auto node = std::make_shared<TextNode>(*entry.node);
    if (IsPath(*node)) {
      const auto points = PointsOf(*node);
      for (std::size_t i = 0; i < points.size(); ++i)
        MovePoint(*node, i, Transform(change, points[i]));
    } else {
      // How high it stands above the ground stays the same, because Vexx and the enemies do not grow with the map.
      const Vector place = VectorOf(*node, "pos");
      const auto below = m_stage->HitGround({place + Vector{0, 0.05f, 0}, {0, -1, 0}});
      const float height = below && below->distance < 3 ? below->distance - 0.05f : 0;
      SetVector(*node, "POS", Transform(change, place - Vector{0, height, 0}) + Vector{0, height, 0});
      if (turn != 0) {
        Vector degrees = VectorOf(*node, "rot");
        degrees[1] = std::remainder(degrees[1] + turn, 360.0f);
        SetVector(*node, "ROT", degrees);
      }
    }
    changed.push_back({entry.key, std::move(node)});
  }
  document->Replace(changed, label, gesture);
}

void Session::FindMap(const fs::path& map) {
  const auto found = m_project.levels.find(m_lostLevel);
  if (found == m_project.levels.end() || m_lostMap.empty())
    return;
  LevelDocument& document = found->second.document;
  const auto key = FindWorld(document);
  auto world = key ? World::Read(*document.Find(*key)) : std::nullopt;
  if (!world)
    return;
  (world->solid == m_lostMap ? world->solid : world->map) = PathToText(map);
  document.Change({*key}, [&](TextNode& node) {
    const long long id = IdOf(node);
    node = world->Write();
    node.parts.insert(node.parts.begin(), TextNode::Whole("ID", id, 1));
  }, "Find the map");
  OpenLevel(m_lostLevel);
}

void Session::RemoveWorld() {
  if (!IsWorld() || IsBusy())
    return;
  m_project.levels.erase(m_project.openLevel);
  m_project.openLevel.clear();
  m_textFor.clear();
  m_stage.reset();
  m_ground = {};
  m_worldNode.reset();
  m_selected.clear();
  point.reset();
  Say("The world is no longer in the project. Its map is still where it was.");
}

std::optional<LevelDocument> Session::ReadOther(const std::string& level) {
  std::string error;
  auto read = IsBusy() || !m_files ? std::nullopt : ReadLevel(*m_files, level, error);
  if (!read) {
    Say("This level cannot be read: " + error, true);
    return std::nullopt;
  }
  return std::move(read->document);
}

std::optional<GameFilesOut> Session::Build(const std::string& level, LevelDocument& document, std::string& error) const {
  auto own = BuildOwnModels(document, [this](const OwnModel& model, std::string& problem) { return MapOfOwn(model, problem); }, error);
  if (!own || !IsWorldName(level))
    return own;
  if (const auto found = FindWorld(document)) // the project may have moved together with its files
    if (auto moved = World::Read(*document.Find(*found))) {
      for (std::string* const file : {&moved->music, &moved->picture})
        if (!file->empty())
          *file = PathToText(FindMapFile(*file, m_projectFile.parent_path()));
      document.Change({*found}, [&](TextNode& node) { node.parts = moved->Write().parts; }, "");
    }
  const auto whole = [&](std::optional<GameFilesOut> out) {
    if (out)
      out->merge(*own);
    return out;
  };
  if (level == m_project.openLevel && m_ground.map)
    return whole(BuildWorld(level, document, *m_ground.map, m_ground.solid.get(), error));
  const auto key = FindWorld(document);
  const auto world = key ? World::Read(*document.Find(*key)) : std::nullopt;
  if (!world) {
    error = "its settings are damaged";
    return std::nullopt;
  }
  const Maps maps = OpenMaps(*world, m_projectFile.parent_path(), error);
  return maps.lost.empty() ? whole(BuildWorld(level, document, *maps.map, maps.solid.get(), error)) : std::nullopt;
}

} // namespace vexxed::editor
