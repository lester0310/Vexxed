// The worker reads one model, its pictures and the geometry for the overlays.
#pragma once

#include "animation/face.hpp"
#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/film.hpp"
#include "files/game_files.hpp"
#include "files/matrix.hpp"
#include "files/model.hpp"
#include "files/vector.hpp"
#include "mods/glb_loader.hpp"
#include "video/model.hpp"

#include <filesystem>
#include <stop_token>

namespace vexxed::explorer {

struct WireMesh {
  std::vector<Vector> positions;
  std::vector<std::array<std::size_t, 3>> triangles;
  std::vector<std::array<std::size_t, 2>> edges;
};

struct Preview {
  std::optional<Model> model;
  std::optional<Character> character;
  std::optional<ExpressionTargets> targets;
  std::vector<Film> textures;
  std::vector<Vector> positions;
  std::vector<std::array<std::size_t, 3>> triangles;
  std::vector<std::array<std::size_t, 2>> edges;
  bool isLevel = false;
  std::vector<PlacedModel> levelModels;
  std::vector<PlacedCharacter> levelCharacters;
  std::vector<WireMesh> levelModelWire;
  std::vector<WireMesh> levelCharacterWire;
  std::string error, warning;
  // About the .glb file that is shown in place of the model. If it cannot be used, the model of the disc is there, and the reason.
  std::optional<GlbReport> replacement;
  std::string replacementError;

  void ShowTextures(bool show);
  static Preview Read(GameFiles& files, const std::string& path, std::stop_token stop = {}, const std::filesystem::path& glb = {});

private:
  bool m_textured = true;
  std::vector<MaterialSet::Material> m_alternate;
  std::vector<std::vector<MaterialSet::Material>> m_levelModelAlt;
  std::vector<std::vector<MaterialSet::Material>> m_levelCharacterAlt;
};

struct Clip {
  std::string model, name, error, warning;
  std::optional<Animation> animation;
  FaceClip face;

  static Clip Read(GameFiles& files, const std::string& model, const std::string& animation,
                   const ExpressionTargets* targets, const ExpressionNames& expressions, std::stop_token stop = {});
};

struct Orbit {
  // The characters face down the negative Z axis.
  float yaw = 2.90f, pitch = 0.10f;
  float panX = 0, panY = 0; // fractions of the preview width and height
  float zoom = 1;

  void Turn(float x, float y);
  void Zoom(float steps);
  Matrix View(const Vector& center, float distance) const;
};

// Measure the projected vertices once, so resizing keeps the initial framing and orbiting never changes the zoom.
struct Framing {
  Vector center{};
  float radius = 0, halfWidth = 0, halfHeight = 0;

  explicit Framing(const std::vector<Vector>& positions);
  float Distance() const { return 4 * radius; }
  float FieldOfView(float aspect, float zoom) const;
};

} // namespace vexxed::explorer
