#include "catalog.hpp"

#include "discovery.hpp"
#include "triangles.hpp"
#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/compiled_text.hpp"
#include "files/model.hpp"

#include <set>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

Category CategoryOf(const std::string& name, int& world) {
  if (name.starts_with("data\\levels\\") && name.ends_with(".atr")) {
    constexpr std::string_view prefix = "data\\levels\\world";
    if (name.starts_with(prefix) && name.size() > prefix.size() + 1 && name[prefix.size() + 1] == '\\') {
      const char number = name[prefix.size()];
      if (number >= '1' && number <= '6') {
        world = number - '0';
        return Category::Worlds;
      }
    }
    return Category::OtherLevels;
  }
  constexpr std::string_view actors = "data\\actors\\";
  if (!name.starts_with(actors))
    return Category::OtherModels;
  const auto folder = std::string_view(name).substr(actors.size());
  if (folder.starts_with("jinx\\"))
    return Category::Vexx;
  if (folder.starts_with("creatures_main_characters\\"))
    return Category::MainCharacters;
  if (folder.starts_with("creatures\\"))
    return Category::Enemies;
  if (folder.starts_with("creatures_boss_characters\\"))
    return Category::Bosses;
  if (folder.starts_with("cinema_actors\\"))
    return Category::MovieCharacters;
  return Category::Objects;
}

std::string FileName(const std::string& text) {
  const std::string name = CleanFileName(text);
  const auto root = name.find("data\\");
  return root == std::string::npos ? name : name.substr(root);
}

void AddType(Catalog& catalog, const Bytes& data) {
  std::string error;
  const auto parts = ParseCompiledText(data, error);
  if (!parts)
    return;
  for (const auto& actor : *parts) {
    const auto* mesh = actor.Find("actor_mesh");
    const auto* modes = actor.Find("modes");
    if (!mesh || !modes)
      continue;
    const auto model = FileName(mesh->text);
    if (!model.ends_with(".atf"))
      continue;
    for (const auto& mode : modes->parts) {
      for (const auto& animation : mode.parts) {
        const auto* file = animation.name == "anim" ? animation.Find("anim_file") : nullptr;
        if (!file)
          continue;
        auto& expressions = catalog.types[model][FileName(file->text)];
        if (expressions.IsEmpty())
          expressions = ExpressionNames::Read(actor, animation);
      }
    }
  }
}

void AddAnimation(Catalog& catalog, GameFiles& files, const std::string& name) {
  auto& clip = catalog.animations.emplace_back();
  clip.name = name;
  const auto data = files.Read(name, clip.error);
  if (const auto animation = data ? Animation::Parse(*data, clip.error) : std::nullopt) {
    clip.bones = animation->bones;
    clip.frames = animation->frames;
    clip.framesPerSecond = animation->framesPerSecond;
  }
}

void InspectModel(GameFiles& files, CatalogItem& item) {
  const auto data = files.Read(item.name, item.error);
  if (!data)
    return;
  if (item.name.ends_with(".atf")) {
    if (const auto character = Character::Parse(*data, item.error)) {
      item.bones = character->bones.size();
      item.vertices = character->vertices.size();
      item.textures = character->textureNames;
      for (const auto& piece : character->pieces)
        item.triangles += ReadTriangles<std::array<std::uint16_t, 3>>(piece.commands).size();
    }
  } else if (const auto model = Model::Parse(*data, item.error)) {
    item.textures = model->textureNames;
    for (const auto& set : model->vertices)
      item.vertices += set.Count();
    item.vertices += 3 * model->triangles.size();
    item.triangles = model->triangles.size();
    for (const auto& strips : model->strips)
      item.triangles += ReadTriangles<std::array<std::uint16_t, 5>>(strips.commands).size();
  }
}

void AddLevels(Catalog& catalog, GameFiles& files, std::stop_token stop) {
  std::map<std::string, std::size_t> models;
  for (std::size_t i = 0; i < catalog.items.size(); ++i)
    models.emplace(catalog.items[i].name, i);
  // Some discs omit names from their lists, even though a level references a readable model.
  std::map<std::string, CatalogItem> unlisted;
  const auto lookup = [&](const std::string& name) -> const CatalogItem& {
    const auto found = models.find(name);
    if (found != models.end())
      return catalog.items[found->second];
    const auto [it, added] = unlisted.try_emplace(name, name);
    if (added)
      InspectModel(files, it->second);
    return it->second;
  };
  for (auto& level : ListLevels(files, {}, stop)) {
    if (stop.stop_requested())
      return;
    auto& item = catalog.items.emplace_back(level.name);
    item.objects = level.objects;
    item.error = std::move(level.error);
    std::set<std::string> textures;
    for (const auto& name : level.models) {
      const auto& model = lookup(name);
      if (!model.error.empty()) {
        if (item.warning.empty())
          item.warning = model.error;
        ++item.missingObjects;
        continue;
      }
      item.triangles += model.triangles;
      item.vertices += model.vertices;
      textures.insert(model.textures.begin(), model.textures.end());
    }
    item.textures.assign(textures.begin(), textures.end());
  }
}

} // namespace

CatalogItem::CatalogItem(const std::string& path) : name(CleanFileName(path)), label(name.substr(name.rfind('\\') + 1)) {
  category = CategoryOf(name, world);
  // Corrections to the folder and known names. An empty label keeps the real file name.
  struct Correction {
    const char* name;
    Category category;
    const char* label;
  };
  static constexpr Correction corrections[] = {
      {"data\\actors\\jinx\\jinx_model.atf", Category::Vexx, "Vexx"},
      {"data\\actors\\cinema_actors\\cinema_vexx\\cinema_vexx_model.atf", Category::MovieCharacters, "Vexx (movies)"},
  };
  for (const auto& correction : corrections) {
    if (name == correction.name) {
      category = correction.category;
      if (*correction.label)
        label = correction.label;
      break;
    }
  }
}

bool CatalogItem::Matches(const std::string& text) const {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    return true;
  const auto last = text.find_last_not_of(" \t\r\n");
  const auto filter = CleanFileName(text.substr(first, last - first + 1));
  return name.find(filter) != std::string::npos || CleanFileName(label).find(filter) != std::string::npos;
}

AnimationMatches Catalog::AnimationsFor(const CatalogItem& item) const {
  AnimationMatches matches;
  if (item.bones == 0 || !item.error.empty())
    return matches;
  const auto folder = item.name.substr(0, item.name.rfind('\\') + 1);
  const auto type = types.find(item.name);
  for (std::size_t i = 0; i < animations.size(); ++i) {
    const auto& clip = animations[i];
    if (clip.bones != item.bones || !clip.error.empty())
      continue;
    const bool named = type != types.end() && type->second.contains(clip.name);
    if (named || (!folder.empty() && clip.name.starts_with(folder)))
      matches.preferred.push_back(i);
    else
      matches.other.push_back(i);
  }
  return matches;
}

Catalog Catalog::Read(GameFiles& files, std::stop_token stop) {
  Catalog catalog;
  const auto warn = [&](const std::string& message) { catalog.warnings.push_back("A file of an inner archive: " + message); };
  const auto type = [&](const Bytes& data) { AddType(catalog, data); };
  const auto names = FindNames(files, {".mtf", ".atf", ".anm"}, {warn, type, stop});
  for (const auto& name : names) {
    if (stop.stop_requested())
      return {};
    if (name.ends_with(".anm")) {
      AddAnimation(catalog, files, name);
      continue;
    }
    InspectModel(files, catalog.items.emplace_back(name));
  }
  AddLevels(catalog, files, stop);
  if (stop.stop_requested())
    return {};
  return catalog;
}

} // namespace vexxed
