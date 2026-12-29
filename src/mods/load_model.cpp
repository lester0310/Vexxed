#include "mods/load_model.hpp"

#include "mods/glb_files.hpp"
#include "mods/picture_file.hpp"

#include <cstdio>
#include <set>
#include <utility>

namespace vexxed {
namespace {

// Shows what a mod does, once: the same model is read again for every level that has it.
void Tell(const std::string& message, bool isWarning) {
  static std::set<std::string> told;
  if (told.insert(message).second)
    std::fprintf(isWarning ? stderr : stdout, "%s%s\n", isWarning ? "WARNING: " : "", message.c_str());
}

// Reads the .glb file that a mod has for this model, if there is one. If it cannot be used, the game shows its own model.
template <typename Load>
auto LoadReplacement(GameFiles& files, const std::string& name, Load&& load) -> decltype(load(std::declval<const GlbFile&>(), std::declval<std::string&>())) {
  const auto path = FindModOverride(files, name, ".glb");
  if (!path)
    return std::nullopt;
  std::string error;
  const auto file = GlbFile::Open(files, *path, error);
  auto out = file ? load(*file, error) : std::nullopt;
  if (!out) {
    Tell("the mod " + path->string() + " cannot be used: " + error, true);
    return std::nullopt;
  }
  Tell("mod: " + path->string(), false);
  for (const std::string& warning : out->report.warnings)
    Tell(path->filename().string() + ": " + warning, true);
  return out;
}

std::vector<Film> LoadTextures(GameFiles& files, const std::vector<std::string>& names, std::vector<std::optional<Film>> own, TextureCache& cache) {
  std::vector<Film> out;
  for (std::size_t i = 0; i < names.size(); ++i)
    out.push_back(own[i] ? std::move(*own[i]) : std::move(LoadTextures(files, {names[i]}, cache)[0]));
  return out;
}

} // namespace

std::optional<Texture> LoadTexture(GameFiles& files, const std::string& name, std::string& error) {
  if (const auto path = FindModOverride(files, name, ".png")) {
    std::string problem;
    const auto file = ReadWholeFile(*path, problem);
    if (const auto picture = file ? PictureFile::Read(*file, problem) : std::nullopt)
      return picture->ToTexture();
    Tell("the mod " + path->string() + " cannot be used: " + problem, true);
  }
  const auto data = files.Read(name, error);
  return data ? Texture::Parse(*data, error) : std::nullopt;
}

std::optional<LoadedModel> LoadFixedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error) {
  if (auto mod = LoadReplacement(files, name, [&](const GlbFile& file, std::string& problem) { return file.LoadModel(name, problem); })) {
    auto textures = LoadTextures(files, mod->model.textureNames, std::move(mod->textures), cache);
    return LoadedModel{std::move(mod->model), std::move(textures)};
  }
  const auto data = files.Read(name, error);
  auto model = data ? Model::Parse(*data, error) : std::nullopt;
  if (!model)
    return std::nullopt;
  auto textures = LoadTextures(files, model->textureNames, cache);
  return LoadedModel{std::move(*model), std::move(textures)};
}

std::optional<LoadedModel> LoadAddedModel(GameFiles& files, const std::string& object, TextureCache& cache) {
  auto mod = LoadReplacement(files, object, [&](const GlbFile& file, std::string& problem) { return file.LoadNewModel(object, problem); });
  if (!mod)
    return std::nullopt;
  auto textures = LoadTextures(files, mod->model.textureNames, std::move(mod->textures), cache);
  return LoadedModel{std::move(mod->model), std::move(textures)};
}

std::optional<LoadedCharacter> LoadSkinnedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error) {
  if (auto mod = LoadReplacement(files, name, [&](const GlbFile& file, std::string& problem) { return file.LoadCharacter(name, problem); })) {
    auto textures = LoadTextures(files, mod->character.textureNames, std::move(mod->textures), cache);
    return LoadedCharacter{std::move(mod->character), std::move(textures), std::move(mod->targets)};
  }
  const auto data = files.Read(name, error);
  auto character = data ? Character::Parse(*data, error) : std::nullopt;
  if (!character)
    return std::nullopt;
  std::optional<ExpressionTargets> targets;
  if (ExpressionTargets::HasTargets(*data)) {
    std::string problem;
    if (!(targets = ExpressionTargets::Parse(*data, problem)))
      std::fprintf(stderr, "WARNING: the face of %s does not move: %s\n", name.c_str(), problem.c_str());
  }
  auto textures = LoadTextures(files, character->textureNames, cache);
  return LoadedCharacter{std::move(*character), std::move(textures), std::move(targets)};
}

std::optional<Film> LoadFilm(GameFiles& files, const std::string& name, std::string& error) {
  Film film;
  if (!name.ends_with(".atlx")) {
    auto texture = LoadTexture(files, name, error);
    if (!texture)
      return std::nullopt;
    film.pictures.push_back(std::move(*texture));
    return film;
  }
  const auto data = files.Read(name, error);
  const auto list = data ? FilmList::Parse(*data, error) : std::nullopt;
  if (!list)
    return std::nullopt;
  film.picturesPerSecond = list->picturesPerSecond;
  for (const std::string& picture : list->names) {
    auto texture = LoadTexture(files, picture, error);
    if (!texture)
      return std::nullopt;
    film.pictures.push_back(std::move(*texture));
  }
  return film;
}

std::vector<Film> LoadTextures(GameFiles& files, const std::vector<std::string>& names, TextureCache& cache) {
  std::vector<Film> textures;
  for (const std::string& name : names) {
    auto found = cache.find(name);
    if (found == cache.end()) {
      std::string error;
      auto texture = LoadFilm(files, name, error);
      if (!texture) {
        std::fprintf(stderr, "WARNING: %s is drawn white: %s\n", name.c_str(), error.c_str());
        texture = Film{{SolidColorTexture({255, 255, 255, 255})}, 0};
      }
      found = cache.emplace(name, std::move(*texture)).first;
    }
    textures.push_back(found->second);
  }
  return textures;
}

} // namespace vexxed
