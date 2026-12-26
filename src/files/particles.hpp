// Reader for the game's particle effects, such as smoke, sparks and fire. Three kinds of plain text files work together:
//   .eff   "*EFFECT = { ... }"   an effect: a list of particles, each with the emitter that makes it
//   .emi   "*EMITDEF = { ... }"  an emitter: where, when and how many particles appear
//   .parx  "*PARTDEF = { ... }"  a particle: how it looks, moves and ends
//
// Between the braces are only values, in a fixed order: numbers, and texts in quotes, separated by spaces, line ends or commas.
// The order is that of the members below, except where a comment says otherwise. Only the links of a particle have names in the
// file. docs/notes/particles.md tells what the values do.
// The rules follow load_particle.cpp, text_file.cpp, part_def.cpp and particle_emitter_base.cpp of Vexx Decompiled.
#pragma once

#include "compiled_text.hpp"
#include "vector.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

// A matrix that is made of a size, then a turn in radians, then a move.
struct ParticleOffset {
  bool used = false;
  Vector scale{1, 1, 1};
  Vector turn{};
  Vector move{};
};

struct ParticleEffect {
  struct Item {
    std::string particle; // as in the files, see ParticleFile
    std::string emitter;  // empty: one particle, without an emitter
    ParticleOffset offset;
  };

  std::vector<Item> items; // at least one; the others belong to the first and move with it
  float radius = 0;        // the effect is not drawn if a ball of this size cannot be seen; 0: not checked

  static bool IsEffect(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid effect.
  static std::optional<ParticleEffect> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

struct ParticleEmitter {
  // Where the particles appear. "Edge" is only the outside of the shape.
  enum class Shape {
    Point, Line, Rectangle, RectangleEdge, Triangle, TriangleEdge, TriangleCenter, Circle, Ball, BallEdge, Box, BoxEdge,
    Cylinder, CylinderEdge, Cone, ConeEdge, Conic, ConicEdge, Enagon, EnagonEdge, Pyramid, PyramidEdge
  };

  int total = 0; // the emitter ends after this many particles; 0: never
  Shape shape = Shape::Point;
  bool alignToShape = false;
  bool randomPoints = false; // take the points of the shape in any order
  float delay = 0;           // seconds between two particles; 0: all at once
  float firstDelay = 0;
  float randomDelay = 0;            // the delay is longer or shorter by up to this
  bool newDelayEachTime = false;    // false: chosen once
  std::array<float, 4> shapeSize{}; // the meaning depends on the shape
  float randomAngle = 0;            // radians
  ParticleOffset offset;
  float chanceOfNone = 0;     // 0 to 1: the emitter itself does not start
  float chance = 0;           // 0 to 1: each particle appears; 0: always
  bool emitsParticle = false; // false: `emits` is the name of an effect
  std::string emits;
  float nearestSquared = 0;  // of the camera, in square meters. Nothing appears when the camera is nearer
  float farthestSquared = 0; // 0: a little more than the camera can see, -1: no limit
  int alive = 0;             // most particles at the same time; 0: no limit
  int points = 1;            // number of places on the shape; 0: anywhere on it
  bool evenOutOfView = false; // missing in older files

  static bool IsEmitter(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid emitter.
  static std::optional<ParticleEmitter> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

struct Particle {
  using Color = std::array<std::uint8_t, 4>; // red, green, blue, alpha

  enum class Align { Parent, Screen, ScreenExact, Collide, GlobalY, GlobalUp, GlobalDown, Direction, Position, ParentsAlign };
  // How the pictures of the texture take turns. "Random" starts with any of them.
  enum class Play { Loop, LoopRandom, Once, OnceRandom, ToEnd, ToEndRandom, PingPong, PingPongRandom, Random, Life, LifeRandom };
  // The point of the texture that is at the position of the particle.
  enum class Anchor { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
  enum class Blend { Normal, Add, Subtract, Multiply, SaturateX2 };
  enum class ColorPick { None, One, Two, Three, Four, Formula };
  enum class ColorRamp { Linear, Accelerate, Decelerate };
  enum class Pulse { None, Loop, LoopRandom, PingPong, PingPongRandom, RandomHold };
  enum class DrawOrder { Behind, Middle, Sorted, Front, SecondRender };

  bool isModel = false; // draw a model and not a texture
  int priority = 0;     // 0, the most important, to 5
  std::array<Color, 4> colors{}; // the first is here in the file, the others are after `pulseMiddle`
  float speed = 1;               // how fast time goes for this particle
  float randomSpeed = 0;         // here and below: longer or shorter, faster or slower by up to this
  int previousCount = 0;         // earlier positions that are drawn too
  int previousStep = 0;          // frames between them
  float lifetime = 0;            // seconds
  float randomLifetime = 0;
  bool followsParent = false;
  bool lifetimeUsesSpeed = false;
  bool endsAfterLifetime = false;
  bool endsWithoutChildren = false;
  bool waitsForChildren = false;
  bool endsAllChildren = false;
  bool levelGravity = false;
  bool linearForces = false;    // of the level
  bool nonlinearForces = false; // of the level
  bool showPrevious = false;
  bool invisible = false;
  bool renderPositionOnly = false; // the name is that of the original; its meaning is open
  float mass = 1;
  float randomMass = 0;
  float bounceEnergy = 0; // the original does not use it
  int ghosts = 0;         // drawn this many times, each with another number for the formulas
  Align align = Align::Parent;
  std::string texture; // or the model, see ParticleTextureFile and ParticleModelFile
  Play play = Play::Loop;
  float picturesPerSecond = 0;
  bool synchronized = false;
  bool speedChangesPictures = false;
  Vector scale{1, 1, 1}; // width, height, and a factor for both
  Vector randomScale{};
  bool stripScale = false;
  bool mirrorHeight = false;
  bool mirrorWidth = false;
  Anchor anchor = Anchor::Center;
  Blend blend = Blend::Normal;
  bool physics = false; // true: moved by the velocity, false: by the formulas
  Vector velocity{};    // meters per second
  Vector randomVelocity{};
  float maxVelocity = -1; // below 0: no limit
  Vector acceleration{};
  Vector turn{}; // radians
  Vector randomTurn{};
  Vector turnSpeed{};
  Vector randomTurnSpeed{};
  Vector turnAcceleration{};
  float maxTurnSpeed = -1; // below 0: no limit
  bool addSourceVelocity = false;
  // Formulas, such as "sin(t*500)"; empty: not used. Position, turn (in degrees) and scale have one for each axis.
  std::string timeFormula;
  std::array<std::string, 3> positionFormula;
  std::array<std::string, 3> turnFormula;
  std::array<std::string, 3> scaleFormula;
  std::string alphaFormula;
  bool useDropIn = false;
  std::string dropIn; // seven numbers come after it, which the original does not use
  ParticleOffset first;
  Vector boundCenter{};
  float boundRadius = 0;
  std::string swoosh; // the trail behind it, an entry of data\swooshes\swooshes.swh; empty: none
  float fadeOut = 0;  // seconds
  float fadeIn = 0;
  bool fadesWithParent = false;
  float gravity = 0; // 1: the normal gravity
  float randomGravity = 0;
  // What the particle causes, for example when it hits something. Each has a part "cause" and a part "events" with the events.
  std::vector<TextPart> links;
  std::array<std::string, 3> colorFormula; // red, green, blue
  ColorPick colorPick = ColorPick::None;
  ColorRamp colorRamp = ColorRamp::Linear;
  Pulse pulse = Pulse::None;
  float pulsesPerSecond = 0;
  float pulseMiddle = 0; // percent
  DrawOrder drawOrder = DrawOrder::Behind;
  float nearScale = 1; // the size changes with the distance of the camera, see `nearDistance`
  float farScale = 1;
  float visibleNearSquared = 0; // distance of the camera, in square meters; -1: the same as 0
  float visibleFarSquared = 0;  // 0: no limit, -1: the same as 99999
  float drag = 0;
  float nearDistance = 0;
  float farDistance = 0;
  std::array<std::uint32_t, 2> usedTextures{}; // one bit for each picture
  Vector endScale{-1, -1, -1};                 // -1: stays the same
  float collisionRadius = 0;
  bool simple = false; // the original uses a lighter kind of particle
  bool postEffect = false;
  bool hiddenFromMe = false; // not in the view of the player it belongs to
  bool hiddenFromOthers = false;
  int frames = 1;     // number of pictures
  int sheetSide = 1;  // a texture holds a grid of this many pictures in each direction: 1, 2, 4, 8 or 16
  float randomPicturesPerSecond = 0;
  bool alwaysUpdate = true;
  int firstFrame = 0;

  static bool IsParticle(const std::vector<std::uint8_t>& file);

  // Returns nothing, and a message in `error`, if the data is not a valid particle.
  static std::optional<Particle> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

// The names in these files have no folder and often no ending. These give the names on the disc.
std::string ParticleFile(std::string_view name); // data\particle\NAME.parx
std::string EmitterFile(std::string_view name);
std::string EffectFile(std::string_view name);
std::string ParticleModelFile(std::string_view name);
// Smoke.tga stands for the pictures smoke001.tgax, smoke002.tgax and so on, up to the first that does not exist.
std::string ParticleTextureFile(std::string_view name, int number); // `number` starts at 1

} // namespace vexxed
