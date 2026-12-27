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

GltfResult Failure(const std::string& message) { return {{}, message, false}; }
GltfResult Cancelled() { return {{}, "Export cancelled.", true}; }

GltfResult Finish(Bytes bytes, const GltfProgress& progress) {
  if (bytes.empty() || (progress && !progress("Complete", 1, 1)))
    return Cancelled();
  return {std::move(bytes), {}, false};
}

bool ReadTextures(GameFiles& files, const MaterialSet& set, const GltfCallbacks& callbacks, std::vector<std::optional<Texture>>& textures) {
  for (const std::string& name : set.textureNames) {
    if (callbacks.progress && !callbacks.progress("Reading textures", textures.size(), set.textureNames.size()))
      return false;
    std::string error;
    auto picture = files.Read(name, error);
    if (name.ends_with(".atlx")) { // several pictures that take turns: the first one
      const auto list = picture ? FilmList::Parse(*picture, error) : std::nullopt;
      picture = list && !list->names.empty() ? files.Read(list->names[0], error) : std::nullopt;
    }
    textures.push_back(picture ? Texture::Parse(*picture, error) : std::nullopt);
    if (!textures.back() && callbacks.warning)
      callbacks.warning("Without the picture " + name + ": " + error);
  }
  return true;
}

std::string FileStem(const std::string& name) {
  const std::size_t start = name.find_last_of('\\') + 1;
  return name.substr(start, name.find_last_of('.') - start);
}

// Saves a fixed model (.mtf), or a level (.atr) with the objects that are visible at first. Characters stand as at the start of their
// animation. The sky is left out.
GltfResult SaveLevelGltf(GameFiles& files, const std::string& name, const GltfCallbacks& callbacks) {
  std::string error;
  std::vector<Level::Object> objects;
  if (name.ends_with(".mtf")) {
    objects.push_back({name, kNoChange, {}, 1, true, false, {}, {}});
  } else {
    auto level = Level::Load(name, [&](const std::string& file, std::string& message) { return files.Read(file, message); }, error);
    if (!level)
      return Failure(name + ": " + error);
    objects = std::move(level->objects);
  }
  std::vector<GltfModel> models;
  std::vector<GltfPlace> places;
  std::map<std::string, std::optional<std::size_t>> known;
  std::size_t done = 0;
  for (const auto& object : objects) {
    if (callbacks.progress && !callbacks.progress("Reading objects", done, objects.size()))
      return Cancelled();
    ++done;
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
        const MaterialSet& materials = model.model ? static_cast<const MaterialSet&>(*model.model) : *model.character;
        if (!ReadTextures(files, materials, callbacks, model.textures))
          return Cancelled();
        found->second = models.size();
        models.push_back(std::move(model));
      } else if (callbacks.warning) {
        callbacks.warning("Without " + object.model + ": " + error);
      }
    }
    if (found->second)
      places.push_back({*found->second, object.place});
  }
  if (places.empty())
    return Failure(name + ": there is nothing to save");
  if (callbacks.info)
    callbacks.info(std::to_string(models.size()) + " models in " + std::to_string(places.size()) + " places");
  return Finish(MakeGltf(FileStem(name), models, places, callbacks.progress), callbacks.progress);
}

using SelectClips = std::function<std::set<std::string>()>;

GltfResult Build(GameFiles& files, const std::string& wanted, const SelectClips& select, const GltfCallbacks& callbacks,
                 std::string& summary) {
  if (callbacks.progress && !callbacks.progress("Reading model or level", 0, 1))
    return Cancelled();
  std::string error;
  const std::string model = CleanFileName(wanted);
  if (!model.ends_with(".atf"))
    return SaveLevelGltf(files, model, callbacks);
  const auto data = files.Read(model, error);
  const auto character = data ? Character::Parse(*data, error) : std::nullopt;
  if (!character)
    return Failure(model + ": " + error);
  std::optional<ExpressionTargets> targets;
  if (ExpressionTargets::HasTargets(*data) && !(targets = ExpressionTargets::Parse(*data, error)))
    return Failure(model + ": " + error);
  GltfCharacter out{FileStem(model), *character, targets ? &*targets : nullptr,
                    NameBones(model, character->bones.size()), {}, {}};
  if (!ReadTextures(files, *character, callbacks, out.textures))
    return Cancelled();
  const auto names = select();
  std::size_t done = 0;
  for (const std::string& name : names) {
    if (callbacks.progress && !callbacks.progress("Reading animations", done, names.size()))
      return Cancelled();
    ++done;
    const auto file = files.Read(name, error);
    auto animation = file ? Animation::Parse(*file, error) : std::nullopt;
    if (!animation)
      return Failure(name + ": " + error);
    if (animation->bones != character->bones.size())
      continue; // of another model
    const std::size_t at = name.find_last_of('\\') + 1;
    if (callbacks.info)
      callbacks.info(name + ": " + std::to_string(animation->frames) + " pictures, " + std::to_string(animation->framesPerSecond) + " per second");
    out.clips.push_back({name.substr(at, name.size() - 4 - at), std::move(*animation)});
  }
  auto result = Finish(MakeGltf(out, callbacks.progress), callbacks.progress);
  summary = std::to_string(character->bones.size()) + " bones, " + std::to_string(out.clips.size()) + " animations, " +
            std::to_string(result.bytes.size()) + " bytes";
  return result;
}

} // namespace

GltfResult ExportGltf(GameFiles& files, const std::string& wanted, const std::set<std::string>& animations,
                      const GltfCallbacks& callbacks) {
  const auto name = CleanFileName(wanted);
  const bool level = name.starts_with("data\\levels\\") && name.ends_with(".atr");
  if (!name.ends_with(".atf") && !name.ends_with(".mtf") && !level)
    return Failure(name + ": select a model or level");
  std::set<std::string> clips;
  for (const auto& animation : animations) {
    const auto clip = CleanFileName(animation);
    if (!clip.ends_with(".anm"))
      return Failure(clip + ": select an animation");
    clips.insert(clip);
  }
  std::string summary;
  std::vector<std::string> warnings;
  auto events = callbacks;
  events.warning = [&](const std::string& message) {
    warnings.push_back(message);
    if (callbacks.warning)
      callbacks.warning(message);
  };
  auto result = Build(files, name, [&] { return std::move(clips); }, events, summary);
  result.warnings = std::move(warnings);
  if (callbacks.info && result.error.empty() && !summary.empty())
    callbacks.info(summary);
  return result;
}

int SaveGltf(GameFiles& files, const std::string& wanted, const char* path, const std::vector<std::string>& texts,
             const std::function<std::set<std::string>()>& findAnimations) {
  const auto select = [&] {
    // A full name can work even if the PlayStation 2 disc does not list it.
    auto names = findAnimations();
    for (const auto& text : texts)
      if (const auto name = CleanFileName(text); name.ends_with(".anm") && files.Has(name))
        names.insert(name);
    std::erase_if(names, [&](const std::string& name) {
      return std::none_of(texts.begin(), texts.end(), [&](const auto& text) { return name.find(CleanFileName(text)) != std::string::npos; });
    });
    return names;
  };
  const auto warn = [](const std::string& message) { std::fprintf(stderr, "%s\n", message.c_str()); };
  const auto info = [](const std::string& message) { std::printf("%s\n", message.c_str()); };
  std::string summary;
  const auto result = Build(files, wanted, select, {{}, warn, info}, summary);
  if (!result.error.empty()) {
    warn("ERROR: " + result.error);
    return 1;
  }
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(result.bytes.data()), static_cast<std::streamsize>(result.bytes.size()));
  if (!file.flush()) {
    warn(std::string("ERROR: Cannot write ") + path);
    return 1;
  }
  if (!summary.empty())
    info(summary);
  return 0;
}

} // namespace vexxed
