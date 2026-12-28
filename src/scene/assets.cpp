#include "scene/assets.hpp"

#include "animation/pose.hpp"
#include "files/character.hpp"
#include "files/game_text.hpp"
#include "files/model.hpp"
#include "mods/glb_loader.hpp"
#include "mods/png_texture.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <utility>

namespace vexxed {
namespace {

std::optional<std::vector<std::uint8_t>> ReadDiskFile(const std::filesystem::path& path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "cannot open " + path.string();
    return std::nullopt;
  }
  return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), {}};
}

} // namespace

std::optional<Texture> LoadTexture(GameFiles& files, const std::string& name, std::string& error) {
  if (const auto pngPath = FindModOverride(files, name, ".png")) {
    std::string modErr;
    if (const auto bytes = ReadDiskFile(*pngPath, modErr)) {
      if (auto tex = DecodePngTexture(*bytes, modErr))
        return tex;
    }
    std::fprintf(stderr, "WARNING: PNG mod %s failed (%s); falling back to disc texture\n", pngPath->string().c_str(), modErr.c_str());
  }
  const auto data = files.Read(name, error);
  return data ? Texture::Parse(*data, error) : std::nullopt;
}

std::optional<LoadedModel> LoadFixedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error) {
  if (const auto glbPath = FindModOverride(files, name, ".glb")) {
    std::string modErr;
    if (const auto bytes = ReadDiskFile(*glbPath, modErr)) {
      if (auto glb = LoadGlbModel(*bytes, modErr, glbPath->parent_path())) {
        std::printf("[mod] Loaded GLB model %s for %s\n", glbPath->string().c_str(), name.c_str());
        return LoadedModel{std::move(glb->model), std::move(glb->textures)};
      }
    }
    std::fprintf(stderr, "WARNING: GLB mod %s failed (%s); falling back to disc model\n", glbPath->string().c_str(), modErr.c_str());
  }
  const auto data = files.Read(name, error);
  auto model = data ? Model::Parse(*data, error) : std::nullopt;
  if (!model)
    return std::nullopt;
  auto textures = LoadTextures(files, model->textureNames, cache);
  return LoadedModel{std::move(*model), std::move(textures)};
}

std::optional<LoadedCharacter> LoadSkinnedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error) {
  const auto data = files.Read(name, error);
  auto orig = data ? Character::Parse(*data, error) : std::nullopt;
  if (!orig)
    return std::nullopt;
  std::optional<ExpressionTargets> origTargets;
  if (ExpressionTargets::HasTargets(*data)) {
    std::string faceErr;
    origTargets = ExpressionTargets::Parse(*data, faceErr);
    if (!origTargets)
      std::fprintf(stderr, "WARNING: the face of %s does not move: %s\n", name.c_str(), faceErr.c_str());
  }
  if (const auto glbPath = FindModOverride(files, name, ".glb")) {
    std::string modErr;
    if (const auto bytes = ReadDiskFile(*glbPath, modErr)) {
      const auto boneNames = NameBones(name, orig->bones.size());
      if (auto glb = LoadGlbCharacter(*bytes, *orig, boneNames, origTargets ? &*origTargets : nullptr, modErr, glbPath->parent_path())) {
        std::printf("[mod] Loaded GLB character %s for %s\n", glbPath->string().c_str(), name.c_str());
        return LoadedCharacter{std::move(glb->character), std::move(glb->textures), std::move(glb->targets)};
      }
    }
    std::fprintf(stderr, "WARNING: GLB mod %s failed (%s); falling back to disc character\n", glbPath->string().c_str(), modErr.c_str());
  }
  auto textures = LoadTextures(files, orig->textureNames, cache);
  return LoadedCharacter{std::move(*orig), std::move(textures), std::move(origTargets)};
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
        texture = Film{{WhiteTexture()}, 0};
      }
      found = cache.emplace(name, std::move(*texture)).first;
    }
    textures.push_back(found->second);
  }
  return textures;
}

bool LoadText(GameFiles& files, const std::string& textFile, long firstLine, Scene& scene, std::string& error) {
  const auto fontData = files.Read(kFont, error);
  if (!fontData || !(scene.font = Font::Parse(*fontData, error)))
    return false;
  if (!(scene.fontTexture = LoadTexture(files, scene.font->textureName, error)))
    return false;
  const auto data = files.Read(textFile, error);
  const auto texts = data ? ParseTexts(*data, error) : std::nullopt;
  if (!texts)
    return false;
  for (const auto& [number, text] : *texts) {
    if (number >= firstLine)
      scene.text += std::to_string(number) + "  " + text + "\n";
  }
  return true;
}

std::optional<Face> LoadFace(const std::string& name, const std::vector<std::uint8_t>& model) {
  if (!ExpressionTargets::HasTargets(model))
    return std::nullopt;
  std::string error;
  auto targets = ExpressionTargets::Parse(model, error);
  if (!targets) {
    std::fprintf(stderr, "WARNING: the face of %s does not move: %s\n", name.c_str(), error.c_str());
    return std::nullopt;
  }
  return Face(std::move(*targets));
}

FaceClip LoadFaceClip(GameFiles& files, const Face& face, const ExpressionNames& names) {
  return FaceClip::Load(
      names, face.Targets(), [&](const std::string& name, std::string& error) { return files.Read(name, error); },
      [](const std::string& message) { std::fprintf(stderr, "WARNING: an expression is missing: %s\n", message.c_str()); });
}

void LoadBlink(GameFiles& files, Face& face, const std::optional<BlinkNames>& blink) {
  if (!blink)
    return;
  const auto clip = LoadFaceClip(files, face, {{}, {blink->cue}});
  if (!clip.cues.empty())
    face.SetBlink(clip.cues[0], *blink);
}

const Face* MoveFace(std::optional<Scene::Expressions>& expressions, const Animation& animation, float time, float seconds) {
  if (!expressions)
    return nullptr;
  auto& [face, clip, before, lastSeconds] = *expressions;
  face.Update(clip, before, time, animation.Length(), seconds - lastSeconds);
  before = time;
  lastSeconds = seconds;
  return &face;
}

bool LoadModel(GameFiles& files, const std::string& modelFile, const std::string& animationFile,
               const std::string& expressionFile, Scene& scene, std::string& error) {
  const auto data = files.Read(modelFile, error);
  if (!data)
    return false;
  TextureCache cache;
  std::optional<ExpressionTargets> targets;
  if (Model::HasSkeleton(*data)) {
    auto loaded = LoadSkinnedModel(files, modelFile, cache, error);
    if (!loaded)
      return false;
    scene.character = std::move(loaded->character);
    scene.modelTextures = std::move(loaded->textures);
    targets = std::move(loaded->targets);
  } else {
    auto loaded = LoadFixedModel(files, modelFile, cache, error);
    if (!loaded)
      return false;
    scene.model = std::move(loaded->model);
    scene.modelTextures = std::move(loaded->textures);
  }
  if (scene.character)
    scene.characterVertices = scene.character->vertices;
  if (!animationFile.empty()) {
    const auto animationData = files.Read(animationFile, error);
    if (!animationData || !(scene.animation = Animation::Parse(*animationData, error)))
      return false;
    if (!scene.character || scene.character->bones.size() != scene.animation->bones) {
      error = "This animation belongs to another model: the number of bones is different.";
      return false;
    }
    if (!expressionFile.empty() && targets) {
      Face face(std::move(*targets));
      auto clip = LoadFaceClip(files, face, {expressionFile, {}});
      scene.expressions = Scene::Expressions{std::move(face), std::move(clip)};
    }
    // The camera shows this box.
    FindBox(*scene.character, *scene.animation, scene.character->low, scene.character->high);
  }
  return true;
}

ParticleEffects::Files EffectFiles(GameFiles& files, TextureCache& cache) {
  return {[&files](const std::string& name, std::string& error) { return files.Read(name, error); },
          [&files](const std::string& name, std::string& error) { return LoadTexture(files, name, error); },
          [&files, &cache](const std::string& name, std::string& error) -> std::optional<PlacedModel> {
            auto loaded = LoadFixedModel(files, name, cache, error);
            if (!loaded)
              return std::nullopt;
            return PlacedModel{std::move(loaded->model), std::move(loaded->textures), {}};
          }};
}

bool LoadEffect(GameFiles& files, const std::string& effectFile, Scene& scene, std::string& error) {
  TextureCache cache;
  scene.effects = std::make_unique<ParticleEffects>();
  const std::size_t number = scene.effects->Load(effectFile, EffectFiles(files, cache), error);
  if (number == ParticleLibrary::kNone)
    return false;
  const auto box = scene.effects->FindBox(number);
  if (!box) {
    error = "This effect shows nothing by itself.";
    return false;
  }
  scene.effect = {number, 0, box->first, box->second};
  return true;
}

std::map<std::string, SavedValueList> ReadSavedValueLists(GameFiles& files) {
  std::map<std::string, SavedValueList> lists;
  std::string error;
  for (const auto& [name, entry] : files.Names()) {
    if (!name.starts_with("data\\history\\") || !name.ends_with(".hst"))
      continue;
    if (const auto file = files.Read(name, error))
      lists.emplace(name, ParseSavedValues(*file));
    else
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
  }
  return lists;
}

} // namespace vexxed
