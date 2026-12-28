#pragma once

#include "scene/scene.hpp"

#include "files/game_files.hpp"
#include "files/saved_values.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

constexpr char kFont[] = "data/fonts/jinx24font.fnt"; // the default font: the first one in the game's fontindex.txt

struct LoadedModel {
  Model model;
  std::vector<Film> textures;
};

struct LoadedCharacter {
  Character character;
  std::vector<Film> textures;
  std::optional<ExpressionTargets> targets;
};

std::optional<Texture> LoadTexture(GameFiles& files, const std::string& name, std::string& error);
std::optional<Film> LoadFilm(GameFiles& files, const std::string& name, std::string& error);
std::vector<Film> LoadTextures(GameFiles& files, const std::vector<std::string>& names, TextureCache& cache);
std::optional<LoadedModel> LoadFixedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error);
std::optional<LoadedCharacter> LoadSkinnedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error);
bool LoadText(GameFiles& files, const std::string& textFile, long firstLine, Scene& scene, std::string& error);
// `model`: its file. Returns nothing if it has no targets for expressions.
std::optional<Face> LoadFace(const std::string& name, const std::vector<std::uint8_t>& model);
FaceClip LoadFaceClip(GameFiles& files, const Face& face, const ExpressionNames& names);
void LoadBlink(GameFiles& files, Face& face, const std::optional<BlinkNames>& blink);
// `time`: in the animation, `seconds`: since the start
const Face* MoveFace(std::optional<Scene::Expressions>& expressions, const Animation& animation, float time, float seconds);
bool LoadModel(GameFiles& files, const std::string& modelFile, const std::string& animationFile,
               const std::string& expressionFile, Scene& scene, std::string& error);
ParticleEffects::Files EffectFiles(GameFiles& files, TextureCache& cache);
bool LoadEffect(GameFiles& files, const std::string& effectFile, Scene& scene, std::string& error);
// The game's lists of saved values
std::map<std::string, SavedValueList> ReadSavedValueLists(GameFiles& files);

} // namespace vexxed
