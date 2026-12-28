// Fits the skeleton of a .glb file to that of the game's own character.
//
// The game's animations move the game's bones, so a new shape keeps those. The bones of the file only tell which of them each point
// follows, and how the file has turned, moved or scaled the character.
#pragma once

#include "files/character.hpp"
#include "mods/glb_parse.hpp"

#include <functional>

namespace vexxed::glb {

// The characters of the game look along -z, those of glTF along z.
inline constexpr Mat4 kHalfTurn = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};

struct Skin {
  std::vector<std::uint16_t> bones; // of the game, for each joint
  Mat4 toGame = kIdentity;          // takes a point of the mesh to where it is in the game's file
};

class Skeleton {
public:
  // `boneNames`: see NameBones
  Skeleton(const Document& document, const Nodes& nodes, const Character& original, const std::vector<std::string>& boneNames);

  // Nothing, and a message in `error`, if the skin does not fit.
  std::optional<Skin> ReadSkin(std::size_t number, std::vector<std::string>& warnings, std::string& error) const;

  // For a mesh without a skin that hangs on a joint of one, such as a hat: it follows that bone. Nothing for any other mesh.
  std::optional<Skin> Place(const MeshNode& node, const std::function<const Skin*(std::size_t skin)>& getSkin) const;

private:
  std::optional<std::uint16_t> FindBone(const std::string& name) const;
  Mat4 FindPlace(const std::vector<std::optional<std::uint16_t>>& bones, const std::vector<Mat4>& toJoints) const;

  const Document& m_document;
  const Nodes& m_nodes;
  const Character& m_original;
  std::vector<std::string> m_names; // in small letters
  std::vector<Mat4> m_toBones;      // from the character at rest
};

} // namespace vexxed::glb
