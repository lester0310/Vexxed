// Imports glTF 2.0 Binary (.glb) mod replacements for Vexx fixed models (.mtf) and skinned characters (.atf).
#pragma once

#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/film.hpp"
#include "files/model.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vexxed {

struct GlbModel {
  Model model;
  std::vector<Film> textures;
};

struct GlbCharacter {
  Character character;
  std::vector<Film> textures;
  std::optional<ExpressionTargets> targets;
};

// Loads a fixed (non-skinned) model and its textures from a .glb file.
std::optional<GlbModel> LoadGlbModel(std::span<const std::uint8_t> glb, std::string& error,
                                     const std::filesystem::path& baseDir = {});

// Loads a skinned character replacement from a .glb file, keeping `original`'s skeleton so all disc animations still apply.
std::optional<GlbCharacter> LoadGlbCharacter(std::span<const std::uint8_t> glb, const Character& original,
                                             const std::vector<std::string>& boneNames,
                                             const ExpressionTargets* originalTargets, std::string& error,
                                             const std::filesystem::path& baseDir = {});

} // namespace vexxed
