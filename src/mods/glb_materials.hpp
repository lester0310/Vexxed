// Turns the materials of a .glb file into those of the game.
//
// glTF knows one picture for each material, while the game puts several together: a second picture, baked light, details, reflections. Other
// programs lose all but the first. So a material that still has the name that Vexxed Explorer gave it, such as "crate_1_0" or
// "material_2", keeps everything of the game's own material, and only its picture changes.
#pragma once

#include "mods/glb_loader.hpp"
#include "mods/glb_parse.hpp"

#include <filesystem>

namespace vexxed::glb {

// How a material finds its place in the picture (KHR_texture_transform)
struct Placement {
  std::size_t from = 0, to = 0; // which of the two sets of texture coordinates: in the file, and in the game
  std::array<float, 2> move{0, 0}, scale{1, 1};
  float turn = 0;

  std::array<float, 2> Apply(const std::array<float, 2>& at) const;
};

struct Materials {
  MaterialSet set; // the game's own materials with their numbers, because the game changes some of them by number; then the new ones
  std::vector<std::size_t> numbers;                // in the set, for each material of the file
  std::vector<std::optional<Film>> pictures;       // one for each texture name; nothing: the file of the game with this name
  std::vector<std::optional<std::size_t>> origins; // for each material of the set, the game's own one that it continues
  std::vector<Placement> placements;               // for each material of the set
  std::vector<std::filesystem::path> files;        // pictures outside of the .glb, from its folder

  // A plain white material for a shape without one. Adds it at the first call.
  std::size_t White();
  // Forgets the pictures that no material uses.
  void RemoveUnused();

private:
  std::optional<std::size_t> m_white;
};

// `original`: the model that is replaced. `stem`: the name of its file, without folder and ending.
Materials ReadMaterials(const Document& document, const MaterialSet& original, const std::string& stem, bool isCharacter, const GlbPictures& pictures,
                        std::vector<std::string>& warnings);

} // namespace vexxed::glb
