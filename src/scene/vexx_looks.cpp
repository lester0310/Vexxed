#include "scene/vexx_looks.hpp"

#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/paths.hpp"
#include "scene/assets.hpp"
#include "scene/game_values.hpp"

#include <cstdio>
#include <optional>
#include <string>
#include <utility>

namespace vexxed {
namespace {

constexpr char kMovieModel[] = "data\\actors\\cinema_actors\\cinema_vexx\\cinema_vexx_model.atf";

void LoadLook(GameFiles& files, TextureCache& cache, Scene& scene, const std::string& name, bool hasFace) {
  auto& vexx = *scene.vexx;
  std::string error;
  const auto data = files.Read(name, error);
  auto character = data ? Character::Parse(*data, error) : std::nullopt;
  if (!character || character->bones.size() != scene.levelCharacters[vexx.number].character.bones.size()) {
    std::fprintf(stderr, "WARNING: Vexx cannot look like %s: %s\n", name.c_str(), character ? "it has other bones" : error.c_str());
    return;
  }
  std::optional<ExpressionTargets> targets;
  if (hasFace && vexx.face) {
    if (const auto face = LoadFace(name, *data); face && face->Targets().targets.size() == vexx.face->Targets().targets.size())
      targets = face->Targets();
  }
  auto textures = LoadTextures(files, character->textureNames, cache);
  vexx.looks.emplace(name, Scene::Vexx::Look{std::move(*character), std::move(textures), std::move(targets)});
}

} // namespace

void LoadLooks(GameFiles& files, TextureCache& cache, Scene& scene) {
  auto& vexx = *scene.vexx;
  const auto& usual = scene.levelCharacters[vexx.number];
  vexx.look = vexx.linksLook = CleanFileName(vexx.settings.model);
  vexx.looks.emplace(vexx.look, Scene::Vexx::Look{usual.character, usual.textures, vexx.face ? std::optional(vexx.face->Targets()) : std::nullopt});
  LoadLook(files, cache, scene, kMovieModel, true);
  if (!scene.links)
    return;
  for (const auto& object : scene.links->objects)
    for (const auto& link : object.links.All())
      for (const auto& event : link.events) {
        const std::string name = event.kind == EventKind::Mesh ? LookName(event.parameters.Text("fi")) : "";
        if (name.starts_with("data\\actors\\jinx\\") && !vexx.looks.contains(name))
          LoadLook(files, cache, scene, name, false);
      }
}

void ChangeLook(Scene& scene, const std::string& model) {
  if (!scene.vexx)
    return;
  if (const std::string name = LookName(model); scene.vexx->looks.contains(name))
    scene.vexx->linksLook = name;
  UpdateLook(scene);
}

void UpdateLook(Scene& scene) {
  auto& vexx = *scene.vexx;
  const bool isUsual = vexx.linksLook == CleanFileName(vexx.settings.model);
  const bool isMovie = isUsual && scene.cheats && scene.cheats->movieModel && vexx.looks.contains(kMovieModel);
  const std::string name = isMovie ? kMovieModel : vexx.linksLook;
  if (name == vexx.look)
    return;
  const auto& look = vexx.looks.at(name);
  auto& placed = scene.levelCharacters[vexx.number];
  placed.character = look.character;
  placed.vertices = placed.character.vertices;
  placed.textures = look.textures;
  if (vexx.face && look.face)
    vexx.face->ChangeTargets(*look.face);
  vexx.look = name;
}

} // namespace vexxed
