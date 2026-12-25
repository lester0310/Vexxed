// Reads what a level of the game consists of: its ground, and the objects on it with their places.
//
// Two kinds of files, both compiled texts (see compiled_text.hpp):
//   .atr  a type of object: ACTOR_MESH its model, ACTOR_VARIABLES its usual settings, ACTORINSTANCES a
//         list of objects that belong to it. A level is a type too: its model is the ground.
//   .ati  such a list: ACTOR for each object, with its type, POS, ROT (degrees), SCALE and settings.
// The rules follow scene_level_management_suite.cpp and actor_type_list.cpp of Vexx Decompiled.
#pragma once

#include "matrix.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Level {
  struct Object {
    std::string model; // name of the file
    Matrix place;      // from the model to the level
  };
  struct Start {
    std::array<float, 3> position;
    float degrees; // around the vertical axis; at 0, Vexx looks towards smaller z
  };

  std::vector<Object> objects; // the visible ones that have a model; the ground comes first
  std::optional<Start> start;  // where Vexx appears
  std::size_t hidden = 0;      // objects that the game shows only later, or never, and the sky
  std::size_t unknown = 0;     // objects whose type is not on the disc

  using ReadFile = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name, std::string& error)>;

  // `name` is the level's .atr file. Returns nothing, and a message in `error`, if it cannot be read.
  static std::optional<Level> Load(const std::string& name, const ReadFile& read, std::string& error);
};

// The matrix of an object: first the size, then turns around z, x and y (in degrees), then the move.
Matrix PlaceObject(const std::array<float, 3>& position, const std::array<float, 3>& degrees,
                   const std::array<float, 3>& scale);

} // namespace vexxed
