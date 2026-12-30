// What a level looks like while it is edited: the ground, and the models of its objects at their places.
//
// The reader of the game (files/level.hpp) places each object, one at a time, so that it stands in the editor where it stands in the game.
// Only its file is not that of the disc, but one with this single object.
#pragma once

#include "handles.hpp"
#include "kinds.hpp"
#include "level_document.hpp"

#include "files/game_files.hpp"
#include "game/level_effects.hpp"
#include "files/level.hpp"
#include "files/paths.hpp"
#include "mods/load_model.hpp"
#include "video/model.hpp"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed::editor {

class Stage {
public:
  // `files` must stay, and nobody else may use it while this reads.
  explicit Stage(GameFiles& files) : m_files(files) {}
  // Reads everything that the level needs. This can take a second, and needs no window.
  // `own`: of a level that is not from the game: its ground, as models that are all at the same place
  struct Ground {
    std::vector<std::string> models;
    Matrix place = kNoChange;
  };
  bool Load(const std::string& level, const LevelDocument& document, std::string& error, const Ground* own = nullptr);
  void PlaceGround(const Matrix& place); // only for such a level
  // Colours on top of the ground, for how it is painted. They stand at the same place as the ground.
  void SetPaint(Model model);
  bool showsPaint = false;
  // Brings it up to date after a change of the document. Only reads what is new.
  void Follow(const LevelDocument& document);
  // The files of this type have changed. Call it before Follow.
  void Forget(const std::string& type);
  unsigned VersionOf(const std::string& type) const; // another number after each change of its files

  struct Piece {
    std::size_t mesh;
    Matrix place;
    bool isHidden = false; // the game does not show it at the start, or never
  };
  enum class Shape { None, Box, Ball, Cylinder }; // of a trigger: 1 wide and high, before its place makes it larger
  struct Thing {
    NodePtr node;
    std::string title; // its name, with a number if others have the same one: "SoulJarBlue 3"
    Kind kind = Kind::Other;
    Vector place{}; // of its handles
    std::vector<Piece> pieces;
    Vector low{}, high{}; // the box around all of it, in the level
    Shape shape = Shape::None;
    Matrix shapePlace = kNoChange;
    std::vector<Vector> way{}; // of a path: points on its curve, from its start to its end
    std::shared_ptr<const LevelPath> curve{};
    bool IsMarker() const { return pieces.empty(); } // has no model, so that only a mark shows where it is
  };
  const std::map<Key, Thing>& Things() const { return m_things; }
  const Thing* Find(Key key) const;
  // Draws these things so far away from their places, until the next call. For a look at how they move
  void SetShifts(std::map<Key, Vector> shifts);
  // The corners of the box around a piece, in the level. Bit 0 of the number is x, bit 1 is y, bit 2 is z
  std::array<Vector, 8> Corners(const Piece& piece) const;
  std::vector<std::array<Vector, 3>> TrianglesOf(const Thing& thing) const; // in the level, without what is hidden

  struct Pointed {
    float distance;
    std::optional<Key> key; // nothing: the ground
  };
  // The first thing that the ray meets, but not one of `except`. `hidden`: also what the game does not show, without triggers.
  std::optional<Pointed> PointAt(const Ray& ray, bool hidden, const std::vector<Key>& except = {}) const;
  struct GroundPoint {
    float distance;
    bool isBack; // the ray comes from the side that nobody sees
  };
  std::optional<GroundPoint> HitGround(const Ray& ray) const; // without the objects, but with the models of the player's own

  // Everything, seen with a camera that has been set up. `hidden`: what the game does not show is drawn too, but can be seen through.
  void Draw(const Matrix& view, float seconds, bool hidden);

  // The first model of a type alone, for the catalog. Nothing if it has none.
  struct Sample {
    std::size_t mesh;
    Vector low, high;
  };
  std::optional<Sample> SampleOf(const std::string& type);
  void DrawSample(const Sample& sample, const Matrix& view, float seconds) const;
  // The particle effects that a type has from the start, and where they are if it stands at 0, 0, 0
  std::vector<std::pair<std::string, Matrix>> EffectsOf(const std::string& type);
  GameFiles& Files() { return m_files; }

  const Vector& Low() const { return m_low; }
  const Vector& High() const { return m_high; }
  const std::optional<Level::Start>& Start() const { return m_start; }
  const std::vector<std::string>& Warnings() const { return m_warnings; }
  std::size_t Triangles() const; // of all things together

private:
  struct Face {
    std::array<std::uint32_t, 3> corners;
    bool isTwoSided;
  };
  static constexpr std::size_t kGroup = 32;
  struct Mesh {
    bool isCharacter = false;
    std::size_t number = 0; // in m_models or m_characters
    std::vector<Vector> points;
    std::vector<Face> faces;
    std::vector<std::array<Vector, 2>> groups; // the box around each kGroup faces, so that a ray needs to look at few of them
    Vector low{}, high{};
  };

  std::optional<std::vector<std::uint8_t>> Read(const std::string& name, std::string& error);
  std::optional<std::size_t> FindMesh(const Level::Object& object);
  std::optional<std::size_t> LoadMesh(const Level::Object& object, std::string& error);
  std::size_t AddMesh(Mesh mesh);
  Shape ShapeOf(const std::string& type);
  Thing Make(const NodePtr& node);
  Level::ReadFile ReadAlone(const TextNode& node); // a level with this single object, under the name kLevelFile
  std::optional<Level> Place(const TextNode& node, std::string& error);
  void Measure(Thing& thing) const;
  void GiveTitles();
  void MeasureGround();
  void Arrange(bool hidden); // fills the places of the models

  GameFiles& m_files;
  std::map<std::string, std::optional<std::vector<std::uint8_t>>> m_texts; // .atr and .ati files that were read
  TextureCache m_textures;
  std::map<std::string, std::optional<std::size_t>> m_known; // by model and animation
  std::vector<Mesh> m_meshes;
  std::vector<PlacedModel> m_models;
  std::vector<PlacedCharacter> m_characters;
  std::vector<Piece> m_ground;
  std::vector<PlacedModel> m_paint;
  std::map<Key, Thing> m_things;
  std::map<Key, Vector> m_shifts;
  std::map<std::string, Shape> m_shapes;
  std::map<std::string, std::optional<Sample>> m_samples;
  std::map<std::string, unsigned> m_versions;
  Vector m_low{}, m_high{};
  std::optional<Level::Start> m_start;
  std::vector<std::string> m_warnings;
  std::optional<bool> m_arranged; // for this choice of `hidden`; nothing: it must be done again
};

} // namespace vexxed::editor
