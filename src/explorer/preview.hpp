// The worker reads one model, its pictures and the geometry for the overlays.
#pragma once

#include "files/character.hpp"
#include "files/film.hpp"
#include "files/game_files.hpp"
#include "files/matrix.hpp"
#include "files/model.hpp"
#include "files/vector.hpp"

#include <stop_token>

namespace vexxed::explorer {

struct Preview {
  std::optional<Model> model;
  std::optional<Character> character;
  std::vector<Film> textures;
  std::vector<Vector> positions;
  std::vector<std::array<std::size_t, 3>> triangles;
  std::string error, warning;

  static Preview Read(GameFiles& files, const std::string& path, std::stop_token stop = {});
};

struct Orbit {
  float yaw = -0.28f, pitch = 0.13f;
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
