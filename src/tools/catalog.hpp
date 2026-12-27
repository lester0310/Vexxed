// Models, levels and their animations. A catalog owns its data and never reads the disc after loading.
#pragma once

#include "files/expression_names.hpp"
#include "files/game_files.hpp"

#include <map>
#include <stop_token>
#include <string>
#include <vector>

namespace vexxed {

enum class Category { Vexx, MainCharacters, Enemies, Bosses, MovieCharacters, Objects, Worlds, OtherLevels, OtherModels };

struct CatalogItem {
  std::string name; // full name on disc
  std::string label; // friendly name or just the file name
  Category category = Category::OtherModels;
  int world = 0;
  std::size_t bones = 0, objects = 0;
  std::size_t vertices = 0, triangles = 0; // source positions and non-degenerate triangles, per instance for levels
  std::vector<std::string> textures;
  std::size_t missingObjects = 0;
  std::string warning; // the first missing model of an otherwise readable level
  std::string error;

  explicit CatalogItem(const std::string& path);
  bool Matches(const std::string& text) const;
};

struct CatalogAnimation {
  std::string name;
  std::size_t bones = 0, frames = 0;
  int framesPerSecond = 0;
  std::string error;
};

struct AnimationMatches {
  std::vector<std::size_t> preferred, other; // indices in Catalog::animations
};

struct Catalog {
  std::vector<CatalogItem> items;
  std::vector<CatalogAnimation> animations;
  std::vector<std::string> warnings;
  // Model, then animation. A type can name an animation outside the model's folder.
  std::map<std::string, std::map<std::string, ExpressionNames>> types;

  AnimationMatches AnimationsFor(const CatalogItem& item) const;
  // Call on the worker that owns files. A cancelled scan returns an empty catalog.
  static Catalog Read(GameFiles& files, std::stop_token stop = {});
};

} // namespace vexxed
