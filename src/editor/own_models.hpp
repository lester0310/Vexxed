// Models of the player's own that stand in a level as often as they like: a .glb file, or a simple block. What the editor knows about each is one
// more part of the level's document, as for a world (world.hpp), and the objects have the type that is made from it.
//
// The game takes one size for what touches an object, the same in all directions. So the export makes a type of its own for each size of a model.
#pragma once

#include "world.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vexxed::editor {

enum class Block { Box, Ramp, Round, Ring }; // the last one is not solid: it is a zone, and knows when Vexx comes through
struct BlockInfo {
  const char *name, *help;
  Vector usual; // meters: the size of a new one
};
inline constexpr std::size_t kBlocks = 4;
const BlockInfo& InfoOf(Block block);

struct OwnModel {
  std::string name; // that the player sees
  std::string type; // the file that the objects name; it stays the same
  std::string file; // the .glb, as in PathToText; empty: a block
  Block block = Block::Box;
  std::array<float, 3> color{0.27f, 0.26f, 0.24f}; // of a block
  float scale = 1; // of a file. A block is 1 m large in each direction, so that the scale of an object is its size in meters
  bool isSolid = true;
  bool bothSides = false;
  Surface surface = Surface::Plain; // of all of it. Plain: the edges are ledges where it is high enough
  std::set<std::string> clear{};    // materials whose white is see-through, see MapFile
  bool operator==(const OwnModel&) const = default;

  static bool IsPart(const TextNode& node);
  static std::optional<OwnModel> Read(const TextNode& node); // nothing if it is damaged
  TextNode Write() const;                                    // without an ID
};

inline constexpr char kOwnTypes[] = "data\\actors\\custom\\";
bool IsOwnType(const std::string& type);
std::string NewOwnType(const std::string& name); // a file name that nobody else has

struct OwnEntry {
  Key key;
  OwnModel model;
};
std::vector<OwnEntry> OwnModelsOf(const LevelDocument& document);
std::optional<OwnEntry> FindOwn(const LevelDocument& document, const std::string& type);
Key AddOwnModel(LevelDocument& document, const OwnModel& model, unsigned gesture);
void ChangeOwnModel(LevelDocument& document, Key key, const OwnModel& model, unsigned gesture);
std::string LabelIn(const LevelDocument& document, const std::string& type); // the name of an own model, or as LabelOf
Vector UsualScale(const LevelDocument& document, const std::string& type); // of a new object

std::shared_ptr<const MapFile> MakeBlock(Block block, const std::array<float, 3>& color);

// The files of one type, at this size
std::optional<GameFilesOut> BuildOwn(const OwnModel& model, const std::string& type, const MapFile& map, const Vector& size, std::string& error);
// Takes the place of all sizes in `document` with types of their own, and makes the files of those that are used. `open`: null and an error if a file is gone
using OpenOwn = std::function<std::shared_ptr<const MapFile>(const OwnModel& model, std::string& error)>;
std::optional<GameFilesOut> BuildOwnModels(LevelDocument& document, const OpenOwn& open, std::string& error);

} // namespace vexxed::editor
