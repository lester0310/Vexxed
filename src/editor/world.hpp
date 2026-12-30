// A new level whose ground is a map of its own (.glb). What the editor knows about it, besides its objects, is one more part of the level's
// document. So undo and the project files need nothing special for it. The game never sees that part.
//
// The name of its files begins with data\levels\custom\. No level of the game has such a name.
#pragma once

#include "level_document.hpp"
#include "map_file.hpp"

#include "files/collision.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace vexxed::editor {

// What a triangle of the ground is like for Vexx
enum class Surface : std::uint8_t { Plain, Climbable, Ledge, MonkeyBar, Slippery, NoWallGrab, Lava, Air };
inline constexpr std::size_t kSurfaces = 8;
struct SurfaceInfo {
  const char *name, *help;
  std::array<std::uint8_t, 3> color;
};
const SurfaceInfo& InfoOf(Surface surface);

// Where the middle of a triangle is in the map's own file, and where it looks. The number of a triangle would change with each export from
// Blender, but this only does where the map itself is different.
using FaceMark = std::array<std::int32_t, 4>;

struct World {
  std::string title; // that players see; empty: made of the name of its files
  std::string map, solid; // the files, as in PathToText. `solid`: a simpler one for the collision; empty: the map itself
  float scale = 1;
  Vector turn{}, move{}; // degrees, meters
  bool bothSides = false;          // solid from behind too
  std::optional<float> lowest;     // Vexx dies below this height. Nothing: 20 m below the lowest point of the level
  std::map<FaceMark, Surface> paint;
  std::set<std::string> clear; // materials whose white is see-through, see MapFile
  std::string picture;             // a .png or .jpg file for the menu; or empty
  std::string music;               // a .wav file; empty: that of the links
  std::optional<float> hour;       // at the start. Nothing: noon, or as the links say
  std::optional<float> daySeconds; // how long a day takes; 0: the time stands still. Nothing: as in the game
  bool operator==(const World&) const = default;

  Matrix Place() const { return PlaceObject(move, turn, {scale, scale, scale}); }

  static bool IsPart(const TextNode& node);
  static std::optional<World> Read(const TextNode& node); // nothing if it is damaged
  TextNode Write() const;
};

// Of a document. Key: that of the part
std::optional<Key> FindWorld(const LevelDocument& document);

// The marks of all triangles, in their order
std::vector<FaceMark> MarksOf(const MapFile& map);
// How each triangle is painted. Finds it, too, if its middle has moved a tiny bit.
std::vector<Surface> SurfacesOf(const std::map<FaceMark, Surface>& paint, const std::vector<FaceMark>& marks);

void EraseMark(std::map<FaceMark, Surface>& paint, const FaceMark& mark); // also one that has moved a tiny bit

// The ground as the game gets it. `surfaces`: one for each triangle of `map`
CollisionMesh MakeSolid(const MapFile& map, const std::vector<Surface>& surfaces, const Matrix& place, bool bothSides);
extern const std::string kSolidMaterials; // for WriteSolidFile

// Triangles that Vexx could hang on to by their edge: flat enough on top, and with a wall below that is higher than he is.
std::vector<std::size_t> FindLedges(const MapFile& map, const std::vector<Surface>& surfaces, const Matrix& place, bool bothSides);

// The triangles that belong together with this one: `most` degrees at most from one to the next. With 0, only the triangle.
class Neighbors {
public:
  explicit Neighbors(const MapFile& map);
  std::vector<std::size_t> FlatAround(std::size_t face, float degrees) const;

private:
  std::vector<Vector> m_normals;
  std::vector<std::vector<std::uint32_t>> m_beside;
};

bool IsWorldName(const std::string& level);
std::string WorldName(const std::string& title); // of its .atr file
// A level without anything in it
LevelDocument EmptyLevel();

// The file of a type that has nothing but a model. `settings`: those that all of its objects have. `code`: what the game does with it
std::vector<std::uint8_t> TypeFile(const std::string& name, const std::string& model, const std::string& list, std::vector<TextNode> settings = {}, const std::string& code = {});

// All files of the world for the game, by their names.
using GameFilesOut = std::map<std::string, std::vector<std::uint8_t>>;
std::optional<GameFilesOut> BuildWorld(const std::string& level, const LevelDocument& document, const MapFile& map, const MapFile* solid, std::string& error);
// Only its models, at 0, 0, 0 and as large as in the map's file, to show them in the editor. `names`: gets those of the models
std::optional<GameFilesOut> BuildModels(const std::string& level, const MapFile& map, const Matrix& place, const std::set<std::string>& clear, std::vector<std::string>& names, std::string& error);

} // namespace vexxed::editor
