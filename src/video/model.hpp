// Draws fixed models, alone or together with characters as a level.
#pragma once

#include "video/lights.hpp"
#include "animation/pose.hpp"
#include "files/character.hpp"
#include "files/film.hpp"
#include "files/matrix.hpp"
#include "files/model.hpp"
#include "game/level_lights.hpp"

#include <dolphin/mtx.h>

#include <optional>
#include <vector>

namespace vexxed {

// Draws the model in the middle of the screen, as large as fits, turned around its vertical axis.
// `textures` are those that the model names, in the same order. Everything must stay in memory until
// the frame has been drawn. `seconds` moves the textures that can move.
void DrawModel(const Model& model, const std::vector<Film>& textures, float degrees, float seconds);

// The same drawing with the viewport and projection already set by the caller.
void DrawModel(const Model& model, const std::vector<Film>& textures, const Matrix& camera, float seconds);

// A model that stands in one or more places.
struct PlacedModel {
  Model model;
  std::vector<Film> textures;
  std::vector<Matrix> places;
  std::vector<float> opacities{}; // of each place; empty: all are 1
  bool hasFog = true;             // only for DrawBackdrops
  LitKind lit = LitKind::Object;
  float turnSeconds = 0;           // not 0: in each place it turns once in this time, and rises and sinks a little
  bool replacesEffects = false;    // it is all that shows of its objects, instead of their particle effects
};

// The same for a character. In all places it moves in the same way.
struct PlacedCharacter {
  Character character;
  std::vector<Character::Vertex> vertices; // as they are at this moment
  std::vector<Film> textures;
  std::vector<Matrix> places;
  std::vector<float> opacities{}; // as in PlacedModel
  std::optional<CharacterGlow> glow{};
  std::optional<Box> box{};       // around `vertices`, if it is known. Change them with Move and Rest, so that it stays right.

  void Move(const std::vector<Matrix>& bones, const Face* face = nullptr) { box = MoveVertices(character, bones, vertices, face); }
  void Rest() {
    vertices = character.vertices;
    box.reset();
  }
};

// From now on, DrawModels leaves out what is completely outside of a plane, or nothing again. As the camera sees it: see ViewArea::Limit
struct DrawingLimit {
  std::array<float, 3> inward;
  float distance;
};
void LimitDrawing(const std::optional<DrawingLimit>& limit);

// Draws all of them that can be seen from a camera that has been set up, with the lights of SetLights. The same rules count.
// `everything`: also what cannot be seen. Aurora prepares each material when it is drawn for the first time, and
// this takes a moment. Use it for the first frame, so that nothing appears too late afterwards.
void DrawModels(const std::vector<PlacedModel>& models, const std::vector<PlacedCharacter>& characters, const Mtx view,
                float seconds, bool everything = false);

// Draws them in this order, behind everything that comes later and however far away they are. Call it before DrawModels.
void DrawBackdrops(const std::vector<PlacedModel>& models, const Mtx view, float seconds);

} // namespace vexxed
