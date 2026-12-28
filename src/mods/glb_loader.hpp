// Turns a .glb file, as Blender and other programs save it, into a model of the game. It takes the place of one of the game's own: a fixed
// model (.mtf), or a character with a skeleton (.atf). What the file cannot say comes from there: see docs/notes/mods.md.
#pragma once

#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/film.hpp"
#include "files/model.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vexxed {

// Where a .glb file gets other pictures from. Both can be empty.
struct GlbPictures {
  std::filesystem::path folder; // of the file, for pictures that are not inside it
  // A picture of the disc. One that the mod has not changed stays as it is there, with its movement and its own smaller sizes.
  std::function<std::optional<Texture>(const std::string& name)> readOriginal;
};

// What came out of a file, for the person who made it
struct GlbReport {
  std::size_t triangles = 0, vertices = 0;
  std::size_t newPictures = 0, keptMaterials = 0, newMaterials = 0; // kept: with all layers of the game's own
  std::vector<std::string> warnings;                                // whole sentences
  std::vector<std::filesystem::path> files;                         // pictures outside of the .glb, from its folder
};

// The most that fits into a frame together with a level, see video/draw_budget.hpp. The largest model of the game has 32,000 triangles, and
// its largest character 9,000 points. Only characters have the second limit, because all their points are sent again in each frame.
inline constexpr std::size_t kMostGlbTriangles = 40'000, kMostGlbVertices = 20'000;

struct GlbModel {
  Model model;
  std::vector<std::optional<Film>> textures; // one for each texture name; nothing: the game's own file with this name
  GlbReport report;
};

struct GlbCharacter {
  Character character; // with the bones of the original, so that all animations still fit
  std::vector<std::optional<Film>> textures;
  std::optional<ExpressionTargets> targets; // as many as the original has
  GlbReport report;
};

// `original`: the model that it replaces, `name`: its file in the game. Returns nothing, and a message in `error`, if the file cannot be used.
std::optional<GlbModel> LoadGlbModel(std::span<const std::uint8_t> file, const Model& original, const std::string& name,
                                     const GlbPictures& pictures, std::string& error);
std::optional<GlbCharacter> LoadGlbCharacter(std::span<const std::uint8_t> file, const Character& original, const ExpressionTargets* targets,
                                             const std::string& name, const GlbPictures& pictures, std::string& error);

} // namespace vexxed
