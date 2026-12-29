// Reads the models and textures of the game, or what a mod has in their place.
#pragma once

#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/film.hpp"
#include "files/game_files.hpp"
#include "files/model.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

using TextureCache = std::map<std::string, Film>;

struct LoadedModel {
  Model model;
  std::vector<Film> textures;
};

struct LoadedCharacter {
  Character character;
  std::vector<Film> textures;
  std::optional<ExpressionTargets> targets; // for a face that moves
};

// All of these take the files of mods if there are any, also .glb models and .png pictures.
std::optional<Texture> LoadTexture(GameFiles& files, const std::string& name, std::string& error);
std::optional<Film> LoadFilm(GameFiles& files, const std::string& name, std::string& error);
std::vector<Film> LoadTextures(GameFiles& files, const std::vector<std::string>& names, TextureCache& cache);
std::optional<LoadedModel> LoadFixedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error);
std::optional<LoadedCharacter> LoadSkinnedModel(GameFiles& files, const std::string& name, TextureCache& cache, std::string& error);
// The model that a mod has for an object without one, as <its .atr file>.glb. Nothing if no mod has one.
std::optional<LoadedModel> LoadAddedModel(GameFiles& files, const std::string& object, TextureCache& cache);

} // namespace vexxed
