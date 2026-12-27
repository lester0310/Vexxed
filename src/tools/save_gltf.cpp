#include "save_gltf.hpp"

#include "animation/pose.hpp"
#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/film.hpp"
#include "files/level.hpp"
#include "files/model.hpp"
#include "files/texture.hpp"
#include "files/tree_archive.hpp"
#include "gltf.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <optional>
#include <utility>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

int Fail(const std::string& message) {
  std::fprintf(stderr, "ERROR: %s\n", message.c_str());
  return 1;
}

std::vector<std::optional<Texture>> ReadTextures(GameFiles& files, const MaterialSet& set) {
  std::vector<std::optional<Texture>> textures;
  for (const std::string& name : set.textureNames) {
    std::string error;
    auto picture = files.Read(name, error);
    if (name.ends_with(".atlx")) { // several pictures that take turns: the first one
      const auto list = picture ? FilmList::Parse(*picture, error) : std::nullopt;
      picture = list && !list->names.empty() ? files.Read(list->names[0], error) : std::nullopt;
    }
    textures.push_back(picture ? Texture::Parse(*picture, error) : std::nullopt);
    if (!textures.back())
      std::fprintf(stderr, "Without the picture %s: %s\n", name.c_str(), error.c_str());
  }
  return textures;
}

int WriteGltf(const Bytes& bytes, const char* path) {
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  return file.flush() ? 0 : Fail(std::string("Cannot write ") + path);
}

std::string FileStem(const std::string& name) {
  const std::size_t start = name.find_last_of('\\') + 1;
  return name.substr(start, name.find_last_of('.') - start);
}

// Saves a fixed model (.mtf), or a level (.atr) with the objects that are visible at first. Characters stand as at the start of their
// animation. The sky is left out.
int SaveLevelGltf(GameFiles& files, const std::string& name, const char* path) {
  std::string error;
  std::vector<Level::Object> objects;
  if (name.ends_with(".mtf")) {
    objects.push_back({name, kNoChange, {}, 1, true, false, {}, {}});
  } else {
    auto level = Level::Load(name, [&](const std::string& file, std::string& message) { return files.Read(file, message); }, error);
    if (!level)
      return Fail(name + ": " + error);
    objects = std::move(level->objects);
  }
  std::vector<GltfModel> models;
  std::vector<GltfPlace> places;
  std::map<std::string, std::optional<std::size_t>> known;
  for (const auto& object : objects) {
    const auto [found, isNew] = known.emplace(object.model + "|" + object.animation, std::nullopt);
    if (isNew) {
      GltfModel model{FileStem(object.model), {}, {}, {}};
      const auto data = files.Read(object.model, error);
      if (data && Model::HasSkeleton(*data)) {
        model.character = Character::Parse(*data, error);
        const auto clip = model.character && !object.animation.empty() ? files.Read(object.animation, error) : std::nullopt;
        const auto animation = clip ? Animation::Parse(*clip, error) : std::nullopt;
        if (animation && animation->bones == model.character->bones.size()) {
          std::vector<Character::Vertex> moved;
          MoveVertices(*model.character, PoseBones(*model.character, *animation, 0), moved);
          model.character->vertices = std::move(moved);
        }
      } else if (data) {
        model.model = Model::Parse(*data, error);
      }
      if (model.model || model.character) {
        model.textures = ReadTextures(files, model.model ? static_cast<const MaterialSet&>(*model.model) : *model.character);
        found->second = models.size();
        models.push_back(std::move(model));
      } else {
        std::fprintf(stderr, "Without %s: %s\n", object.model.c_str(), error.c_str());
      }
    }
    if (found->second)
      places.push_back({*found->second, object.place});
  }
  if (places.empty())
    return Fail(name + ": there is nothing to save");
  std::printf("%zu models in %zu places\n", models.size(), places.size());
  return WriteGltf(MakeGltf(FileStem(name), models, places), path);
}

} // namespace

int SaveGltf(GameFiles& files, const std::string& wanted, const char* path, const std::vector<std::string>& texts,
             const std::function<std::set<std::string>()>& findAnimations) {
  std::string error;
  const std::string model = CleanFileName(wanted);
  if (!model.ends_with(".atf"))
    return SaveLevelGltf(files, model, path);
  const auto data = files.Read(model, error);
  const auto character = data ? Character::Parse(*data, error) : std::nullopt;
  if (!character)
    return Fail(model + ": " + error);
  std::optional<ExpressionTargets> targets;
  if (ExpressionTargets::HasTargets(*data) && !(targets = ExpressionTargets::Parse(*data, error)))
    return Fail(model + ": " + error);
  GltfCharacter out{FileStem(model), *character, targets ? &*targets : nullptr,
                            NameBones(model, character->bones.size()), {}, {}};
  out.textures = ReadTextures(files, *character);
  // Not all names of a PlayStation 2 disc are known, so a whole name also counts when nothing on the disc lists it.
  std::set<std::string> names = findAnimations();
  for (const std::string& text : texts)
    if (const std::string name = CleanFileName(text); name.ends_with(".anm") && files.Has(name))
      names.insert(name);
  for (const std::string& name : names) {
    if (std::none_of(texts.begin(), texts.end(), [&](const std::string& text) { return name.find(CleanFileName(text)) != std::string::npos; }))
      continue;
    const auto file = files.Read(name, error);
    auto animation = file ? Animation::Parse(*file, error) : std::nullopt;
    if (!animation)
      return Fail(name + ": " + error);
    if (animation->bones != character->bones.size())
      continue; // of another model
    const std::size_t at = name.find_last_of('\\') + 1;
    std::printf("%s: %zu pictures, %d per second\n", name.c_str(), animation->frames, animation->framesPerSecond);
    out.clips.push_back({name.substr(at, name.size() - 4 - at), std::move(*animation)});
  }
  const auto bytes = MakeGltf(out);
  if (WriteGltf(bytes, path) != 0)
    return 1;
  std::printf("%zu bones, %zu animations, %zu bytes\n", character->bones.size(), out.clips.size(), bytes.size());
  return 0;
}

} // namespace vexxed
