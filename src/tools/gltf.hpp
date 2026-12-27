// Writes a character of the game as a binary glTF file (.glb), which Blender and other programs open: its shape, bones, weights,
// facial expressions as shape keys, pictures and animations. Or a level: its ground and the objects on it.
#pragma once

#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/matrix.hpp"
#include "files/model.hpp"
#include "files/texture.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

// Called before each step and once at the end of the export. Return false to cancel and discard the bytes.
using GltfProgress = std::function<bool(const char* step, std::size_t done, std::size_t total)>;

struct GltfClip {
  std::string name;
  Animation animation; // with as many bones as the character
};

struct GltfCharacter {
  std::string name;
  const Character& character;
  const ExpressionTargets* targets = nullptr;        // none: a face that does not move
  std::vector<std::string> boneNames;                // one for each bone
  std::vector<std::optional<Texture>> textures;      // one for each of its texture names; nothing if it could not be read
  std::vector<GltfClip> clips;
};

std::vector<std::uint8_t> MakeGltf(const GltfCharacter& input, const GltfProgress& progress = {});

// A shape of a level, which can stand in several places. It has one of the two: a fixed model, or a character that does not move.
struct GltfModel {
  std::string name;
  std::optional<Model> model;
  std::optional<Character> character;
  std::vector<std::optional<Texture>> textures; // as in GltfCharacter
};
struct GltfPlace {
  std::size_t model = 0;
  Matrix place = kNoChange;
};

// glTF knows only one picture for each material, and no baked light. The game's own layers are in the `extras` of each material:
// "layers", a list of [kind, image or -1, texture coordinates, opacity, scale u, scale v], see MaterialSet::Layer. The colours of the
// vertices are those of the game, where the opacity mixes the first two pictures.
std::vector<std::uint8_t> MakeGltf(const std::string& name, const std::vector<GltfModel>& models, const std::vector<GltfPlace>& places,
                                   const GltfProgress& progress = {});

// The files of the game do not name Vexx's bones. These names follow from its hot points, such as "glove_left", and from where the
// bones are. For any other model: bone_00 and so on.
std::vector<std::string> NameBones(const std::string& model, std::size_t count);

} // namespace vexxed
