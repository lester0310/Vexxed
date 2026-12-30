// Reads what a level of the game consists of: its ground, and the objects on it with their places.
//
// Two kinds of files, both compiled texts (see compiled_text.hpp):
//   .atr  a type of object: ACTOR_MESH its model, ACTOR_VARIABLES its usual settings, ACTORINSTANCES a
//         list of objects that belong to it, SCALE the size of a character. MODES lists what it can do:
//         MODE with a name, in it ANIM for each possible animation, with ANIM_FILE, SCAL its speed and
//         PLAY, 0 if it repeats. A level is a type too: its model is the ground.
//         ACTOR_CODE StarField, SkyColorSphere, Sun and Clouds are parts of the sky, see game/sky.hpp.
//   .ati  such a list: ACTOR for each object, with its type, POS, ROT (degrees), SCALE and settings.
// Settings that decide what is solid: TYPE the kinds of an object, COLLIDES the kinds that it cannot pass,
// TOUCHES and IGNORES those that it can, ISWORLD, and A_SOFF 128 for no collision at all. FRICTION is only for
// objects that are not of kind 2, the world: those have the friction of the level. A_MT is what an object is made of.
// The rules follow scene_level_management_suite.cpp, actor_type_list.cpp, and for solid objects
// actor_hierarchy_behavior_suite.cpp and CollidesWith in actor_collision_response.hpp of Vexx Decompiled. For the
// friction, CActor::Setup in actor_collision_response.cpp, basic_physics.cpp and level_fragments.cpp.
#pragma once

#include "collision.hpp"
#include "expression_names.hpp"
#include "matrix.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Level {
  struct Object {
    std::string model; // name of the file
    Matrix place;      // from the model to the level
    std::string animation;    // what a character does at first; empty: nothing
    float animationSpeed = 1;
    bool repeats = true;      // or the animation stops at its end
    bool isVexx = false;
    ExpressionNames expressions; // those of the animation
    std::optional<BlinkNames> blink;
    std::size_t number = 0; // the same as in LinkedLevel::objects
    std::uint32_t carried = 4; // of the animation, see TakePose
    struct Water { // see WaterSurface::Settings
      float tesselation = 0, viscosity = 0, height = 0;
    };
    std::optional<Water> water{};
    bool backwards = false; // play == 3: once and backwards
  };
  // A part of the sky. It moves with the camera, and everything else is in front of it.
  struct Backdrop {
    // The order in which they are drawn
    enum class Kind { AtCamera, ColorSphere, Sun, WithOffset };
    struct Orbit { // of a sun or a moon
      float period = 0; // seconds; 0: one day of the game
      float phase = 0;  // of that time: in seconds, or in days
      float radiusX = 0, radiusZ = 0;
      std::array<float, 3> tilt{}; // degrees
    };
    Kind kind = Kind::AtCamera;
    std::string model;
    Matrix place; // for WithOffset, its position is that from the camera; for the others, it does not count
    std::array<float, 3> turnSeconds{}; // for one turn around each axis; 0: none
    Orbit orbit;
    std::size_t number = 0; // the same as in LinkedLevel::objects
  };
  struct Start {
    std::array<float, 3> position;
    float degrees; // around the vertical axis; at 0, Vexx looks towards smaller z
  };

  // Something that can stop Vexx: the ground, and objects that may be invisible
  struct Solid {
    std::string model; // the file; its shape is in CollisionMesh, if it has any
    Matrix place;
    float friction = 1; // of the surfaces whose material has none of its own
    std::uint32_t types = 0; // the same for what they are made of: CollisionMesh::Material::types
    std::size_t number = 0;  // the same as in LinkedLevel::objects
    bool isGhost = false;    // Vexx touches it, but it never stops him
    std::shared_ptr<const std::vector<CollisionMesh::Shape>> shapes{}; // boxes and balls of its type, or null
    bool hasSurface = true;  // or else only the shapes count, and not the triangles of the model
  };

  std::vector<Solid> solids;   // the ground comes first
  std::vector<Object> objects; // the visible ones that have a model; the ground comes first
  std::vector<Backdrop> backdrops; // the farthest first
  // What is not there at first, but links can show it or make it solid. Ghosts are always here.
  std::vector<Object> laterObjects;
  std::vector<Solid> laterSolids;
  std::optional<float> lowest; // only in levels made for the port: Vexx dies below this height. Else it is 20 m below everything
  // The same: the hour at the start, how many seconds a day takes (0: the time stands still), and a .wav file that is its music
  struct Extras {
    std::optional<float> hour, daySeconds;
    std::string music;
  } extras;
  std::optional<Start> start;  // the entrance; or else where Vexx stands, or else the first place where he can arrive
  std::size_t hidden = 0;      // objects that the game shows only later, or never
  std::size_t unknown = 0;     // objects whose type is not on the disc

  using ReadFile = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name, std::string& error)>;

  // `name` is the level's .atr file. Returns nothing, and a message in `error`, if it cannot be read.
  // `entrance`: the name of the object where Vexx arrives. Without such an object it does not count, as in the game.
  static std::optional<Level> Load(const std::string& name, const ReadFile& read, std::string& error, const std::string& entrance = {});
};

// The matrix of an object: first the size, then turns around z, x and y (in degrees), then the move.
Matrix PlaceObject(const std::array<float, 3>& position, const std::array<float, 3>& degrees,
                   const std::array<float, 3>& scale);
// The angles that PlaceObject needs for this turn. `turn` has no size.
std::array<float, 3> DegreesOf(const Matrix& turn);

} // namespace vexxed
