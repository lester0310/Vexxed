#include "preview.hpp"

#include "animation/pose.hpp"
#include "files/level.hpp"
#include "scene/assets.hpp"
#include "tools/triangles.hpp"
#include "mods/glb_files.hpp"
#include "video/material.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace vexxed::explorer {
namespace {

template <std::size_t N>
void AddStrips(std::vector<std::array<std::size_t, 3>>& triangles, const std::vector<std::uint8_t>& commands,
               std::size_t first) {
  for (const auto& triangle : ReadTriangles<std::array<std::uint16_t, N>>(commands))
    triangles.push_back({first + triangle[0][0], first + triangle[1][0], first + triangle[2][0]});
}

void AddFixed(std::vector<Vector>& positions, std::vector<std::array<std::size_t, 3>>& triangles, const Model& model) {
  std::vector<std::size_t> offsets;
  for (const auto& vertices : model.vertices) {
    offsets.push_back(positions.size());
    for (std::size_t i = 0; i < vertices.Count(); ++i)
      positions.push_back(vertices.Position(i));
  }
  for (const auto& strips : model.strips)
    AddStrips<5>(triangles, strips.commands, offsets[strips.vertices]);
  for (const auto& triangle : model.triangles) {
    const auto first = positions.size();
    for (const auto& corner : triangle.corners)
      positions.push_back(corner.position);
    triangles.push_back({first, first + 1, first + 2});
  }
}

void AddCharacterMesh(std::vector<Vector>& positions, std::vector<std::array<std::size_t, 3>>& triangles,
                      const Character& character, const std::vector<Character::Vertex>& vertices) {
  for (const auto& vertex : vertices)
    positions.push_back(vertex.position);
  for (const auto& piece : character.pieces)
    AddStrips<3>(triangles, piece.commands, 0);
}

std::vector<std::array<std::size_t, 2>> BuildEdges(const std::vector<std::array<std::size_t, 3>>& triangles,
                                                   std::size_t vertexCount) {
  std::vector<std::array<std::size_t, 2>> edges;
  edges.reserve(triangles.size() * 3);
  for (const auto& tri : triangles) {
    for (std::size_t c = 0; c < 3; ++c) {
      std::size_t a = tri[c], b = tri[(c + 1) % 3];
      if (a >= vertexCount || b >= vertexCount || a == b)
        continue;
      if (a > b)
        std::swap(a, b);
      edges.push_back({a, b});
    }
  }
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  return edges;
}

bool AllFinite(const std::vector<Vector>& positions) {
  for (const auto& point : positions)
    for (const float n : point)
      if (!std::isfinite(n))
        return false;
  return true;
}

bool HasBakedLight(const Model& model) {
  return std::any_of(model.materials.begin(), model.materials.end(), [](const auto& material) {
    return std::any_of(material.layers.begin(), material.layers.end(),
                       [](const auto& layer) { return layer.kind == Model::Layer::kLight; });
  });
}

void AppendWarning(std::string& warning, const std::string& message) {
  if (message.empty())
    return;
  if (!warning.empty())
    warning += "\n";
  warning += message;
}

void SwapMaterials(std::vector<MaterialSet::Material>& materials, std::vector<MaterialSet::Material>& alternate) {
  if (alternate.empty()) {
    alternate.resize(materials.size());
    for (std::size_t i = 0; i < materials.size(); ++i)
      alternate[i].twoSided = materials[i].twoSided;
  }
  materials.swap(alternate);
}

void AddBoxCorners(std::vector<Vector>& out, const std::vector<Vector>& local, const Matrix& place) {
  if (local.empty())
    return;
  Vector low = local.front(), high = local.front();
  for (const auto& p : local)
    for (std::size_t a = 0; a < 3; ++a) {
      low[a] = std::min(low[a], p[a]);
      high[a] = std::max(high[a], p[a]);
    }
  for (int ix = 0; ix < 2; ++ix)
    for (int iy = 0; iy < 2; ++iy)
      for (int iz = 0; iz < 2; ++iz) {
        const Vector corner{ix ? high[0] : low[0], iy ? high[1] : low[1], iz ? high[2] : low[2]};
        const auto world = Transform(place, corner);
        if (std::isfinite(world[0]) && std::isfinite(world[1]) && std::isfinite(world[2]))
          out.push_back(world);
      }
}

bool LoadTextures(GameFiles& files, const std::vector<std::string>& names, std::map<std::string, Film>& cache,
                  std::vector<Film>& out, std::string& warning, std::stop_token stop) {
  for (const auto& name : names) {
    if (stop.stop_requested())
      return false;
    auto it = cache.find(name);
    if (it == cache.end()) {
      std::string error;
      auto film = LoadFilm(files, name, error);
      if (!film) {
        AppendWarning(warning, name + " is shown in white. " + error);
        film = Film{{WhiteTexture()}, 0};
      }
      it = cache.emplace(name, std::move(*film)).first;
    }
    out.push_back(it->second);
  }
  return true;
}

Preview ReadLevel(GameFiles& files, const std::string& path, std::stop_token stop) {
  Preview out;
  out.isLevel = true;
  const auto read = [&](const std::string& name, std::string& error) {
    return stop.stop_requested() ? std::nullopt : files.Read(name, error);
  };
  auto level = Level::Load(path, read, out.error);
  if (!level || stop.stop_requested())
    return out;

  std::map<std::string, Film> textureCache;
  struct Entry {
    bool isCharacter = false;
    std::size_t index = 0;
  };
  std::map<std::string, std::optional<Entry>> known;
  std::size_t missingCount = 0;

  for (const auto& object : level->objects) {
    if (stop.stop_requested())
      return {};
    const std::string key = object.model + "|" + object.animation;
    const auto [found, isNew] = known.emplace(key, std::nullopt);
    if (isNew) {
      std::string error;
      const auto data = files.Read(object.model, error);
      if (data && Model::HasSkeleton(*data)) {
        auto character = Character::Parse(*data, error);
        if (character) {
          std::vector<Character::Vertex> vertices = character->vertices;
          if (!object.animation.empty()) {
            const auto clipData = files.Read(object.animation, error);
            const auto anim = clipData ? Animation::Parse(*clipData, error) : std::nullopt;
            if (anim && anim->bones == character->bones.size())
              MoveVertices(*character, PoseBones(*character, *anim, 0), vertices);
          }
          WireMesh wire;
          AddCharacterMesh(wire.positions, wire.triangles, *character, vertices);
          if (AllFinite(wire.positions)) {
            wire.edges = BuildEdges(wire.triangles, wire.positions.size());
            std::vector<Film> textures;
            if (!LoadTextures(files, character->textureNames, textureCache, textures, out.warning, stop))
              return {};
            found->second = Entry{true, out.levelCharacters.size()};
            out.levelCharacters.push_back(PlacedCharacter{std::move(*character), std::move(vertices), std::move(textures), {}});
            out.levelCharacterWire.push_back(std::move(wire));
          }
        }
      } else if (data) {
        auto model = Model::Parse(*data, error);
        if (model) {
          WireMesh wire;
          AddFixed(wire.positions, wire.triangles, *model);
          if (AllFinite(wire.positions)) {
            wire.edges = BuildEdges(wire.triangles, wire.positions.size());
            std::vector<Film> textures;
            if (!LoadTextures(files, model->textureNames, textureCache, textures, out.warning, stop))
              return {};
            const LitKind lit = HasBakedLight(*model) ? LitKind::World : LitKind::Object;
            found->second = Entry{false, out.levelModels.size()};
            out.levelModels.push_back(PlacedModel{std::move(*model), std::move(textures), {}, {}, true, lit});
            out.levelModelWire.push_back(std::move(wire));
          }
        }
      }
      if (!found->second) {
        if (missingCount == 0)
          AppendWarning(out.warning, "Without " + object.model + ": " + error);
        ++missingCount;
      }
    }
    if (found->second) {
      if (found->second->isCharacter) {
        const auto idx = found->second->index;
        out.levelCharacters[idx].places.push_back(object.place);
        AddBoxCorners(out.positions, out.levelCharacterWire[idx].positions, object.place);
      } else {
        const auto idx = found->second->index;
        out.levelModels[idx].places.push_back(object.place);
        AddBoxCorners(out.positions, out.levelModelWire[idx].positions, object.place);
      }
    }
  }
  if (missingCount > 1)
    AppendWarning(out.warning, std::to_string(missingCount) + " level objects could not be loaded.");
  if (out.positions.empty())
    out.error = "This level has no readable geometry.";
  return out;
}

// Returns false, and a message in `out.replacementError`, if the file cannot be used.
bool ReadReplacement(GameFiles& files, const std::string& path, const std::filesystem::path& glb, std::stop_token stop, Preview& out) {
  const auto file = GlbFile::Open(files, glb, out.replacementError);
  if (!file)
    return false;
  std::vector<std::optional<Film>> own;
  if (path.ends_with(".atf")) {
    auto loaded = file->LoadCharacter(path, out.replacementError);
    if (!loaded)
      return false;
    out.character = std::move(loaded->character);
    out.targets = std::move(loaded->targets);
    out.replacement = std::move(loaded->report);
    own = std::move(loaded->textures);
    AddCharacterMesh(out.positions, out.triangles, *out.character, out.character->vertices);
  } else {
    auto loaded = file->LoadModel(path, out.replacementError);
    if (!loaded)
      return false;
    out.model = std::move(loaded->model);
    out.replacement = std::move(loaded->report);
    own = std::move(loaded->textures);
    AddFixed(out.positions, out.triangles, *out.model);
  }
  if (!AllFinite(out.positions)) {
    out.replacementError = "it has an invalid vertex position";
    return false;
  }
  out.edges = BuildEdges(out.triangles, out.positions.size());
  const auto& names = out.model ? out.model->textureNames : out.character->textureNames;
  std::map<std::string, Film> cache;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (own[i])
      out.textures.push_back(std::move(*own[i]));
    else if (!LoadTextures(files, {names[i]}, cache, out.textures, out.warning, stop))
      return false;
  }
  return true;
}

} // namespace

void Preview::ShowTextures(bool show) {
  if (m_textured == show)
    return;
  if (isLevel) {
    if (m_levelModelAlt.size() != levelModels.size())
      m_levelModelAlt.resize(levelModels.size());
    for (std::size_t i = 0; i < levelModels.size(); ++i)
      SwapMaterials(levelModels[i].model.materials, m_levelModelAlt[i]);
    if (m_levelCharacterAlt.size() != levelCharacters.size())
      m_levelCharacterAlt.resize(levelCharacters.size());
    for (std::size_t i = 0; i < levelCharacters.size(); ++i)
      SwapMaterials(levelCharacters[i].character.materials, m_levelCharacterAlt[i]);
    m_textured = show;
    return;
  }
  if (!model && !character)
    return;
  // Keep the original layers intact. Replacing every picture with white would also add white reflections.
  SwapMaterials(model ? model->materials : character->materials, m_alternate);
  m_textured = show;
}

Preview Preview::Read(GameFiles& files, const std::string& path, std::stop_token stop, const std::filesystem::path& glb) {
  if (path.ends_with(".atr"))
    return ReadLevel(files, path, stop);
  Preview out;
  if (!glb.empty()) {
    if (ReadReplacement(files, path, glb, stop, out) || stop.stop_requested())
      return out;
    std::string problem = std::move(out.replacementError);
    out = {};
    out.replacementError = std::move(problem);
  }
  const auto data = files.Read(path, out.error);
  if (!data || stop.stop_requested())
    return out;
  if (path.ends_with(".atf")) {
    out.character = Character::Parse(*data, out.error);
    if (!out.character)
      return out;
    if (ExpressionTargets::HasTargets(*data)) {
      std::string targetError;
      out.targets = ExpressionTargets::Parse(*data, targetError);
      if (!out.targets && !targetError.empty())
        out.warning = "Facial expressions unavailable: " + targetError;
    }
    AddCharacterMesh(out.positions, out.triangles, *out.character, out.character->vertices);
  } else {
    out.model = Model::Parse(*data, out.error);
    if (!out.model)
      return out;
    AddFixed(out.positions, out.triangles, *out.model);
  }
  if (!AllFinite(out.positions)) {
    out.error = "This model has an invalid vertex position.";
    return out;
  }
  out.edges = BuildEdges(out.triangles, out.positions.size());
  std::map<std::string, Film> cache;
  if (!LoadTextures(files, out.model ? out.model->textureNames : out.character->textureNames, cache, out.textures,
                    out.warning, stop))
    return {};
  return out;
}

Clip Clip::Read(GameFiles& files, const std::string& model, const std::string& animation,
                const ExpressionTargets* targets, const ExpressionNames& expressions, std::stop_token stop) {
  Clip out{model, animation, {}, {}, std::nullopt, {}};
  const auto data = files.Read(animation, out.error);
  if (!data || stop.stop_requested())
    return out;
  out.animation = Animation::Parse(*data, out.error);
  if (!out.animation || stop.stop_requested())
    return out;
  if (targets && !expressions.IsEmpty()) {
    const auto read = [&](const std::string& name, std::string& error) {
      return stop.stop_requested() ? std::nullopt : files.Read(name, error);
    };
    const auto warn = [&](const std::string& message) { AppendWarning(out.warning, message); };
    out.face = FaceClip::Load(expressions, *targets, read, warn);
  }
  return out;
}

} // namespace vexxed::explorer
