// Writes a character of the game as a binary glTF file (.glb), which Blender and other programs open: its shape, bones, weights,
// facial expressions as shape keys, pictures and animations.
#pragma once

#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/texture.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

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

std::vector<std::uint8_t> MakeGltf(const GltfCharacter& input);

// The files of the game do not name Vexx's bones. These names follow from its hot points, such as "glove_left", and from where the
// bones are. For any other model: bone_00 and so on.
std::vector<std::string> NameBones(const std::string& model, std::size_t count);

} // namespace vexxed
