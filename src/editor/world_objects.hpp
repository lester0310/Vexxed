// What a new world needs besides its map: Vexx's start, sky, light, fog and music, and the heart that six soul jars show. The links between
// them are made here, as the levels of the game have them.
#pragma once

#include "level_document.hpp"
#include "world.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vexxed::editor {

constexpr char kVexx[] = "data\\actors\\jinx\\jinx.atr", kDeity[] = "data\\actors\\deity\\deity.atr",
               kJar[] = "data\\actors\\pickups\\souljars\\souljarblue\\souljarblue.atr", kShard[] = "data\\actors\\pickups\\shards\\shards.atr",
               kHeart[] = "data\\actors\\pickups\\heart\\wraithheart\\wraithheart.atr";
constexpr int kJars = 6, kShards = 100; // that a heart needs
constexpr float kVexxHeight = 1.3f, kVexxMiddle = 0.62f; // meters; his place is in his middle, so high above the ground

// Of a kind of object, the first one
std::optional<Key> FindType(const LevelDocument& document, const char* type);
std::size_t CountType(const LevelDocument& document, const char* type);

// A new object with the settings that this kind has in the levels of the game. Shards, for one, would else not be remembered.
TextNode NewWorldObject(const std::string& type, const std::string& name, const Vector& position);

// The object that holds what belongs to all of the level. Adds it if there is none.
Key NeedDeity(LevelDocument& document, unsigned gesture);

struct Fog {
  bool isOn = false;
  float begin = 10, end = 400, strength = 1;
  std::array<float, 3> color{0.7f, 0.8f, 0.9f}; // red, green, blue
  bool operator==(const Fog&) const = default;
};
Fog FogOf(const LevelDocument& document);
void SetFog(LevelDocument& document, const Fog& fog, unsigned gesture);

// Takes the place of what the document has. `from`: a level of the game
void CopySky(LevelDocument& document, const LevelDocument& from, unsigned gesture); // with its lights and its fog
bool CopyMusic(LevelDocument& document, const LevelDocument& from, unsigned gesture); // false: that level has none

// Gives each heart that the player has added a place in the saved game that no other one has. In a world, 1 to 81 are free, but for the
// one for 100 shards. In a level of the game, those belong to its own hearts. The place comes from the ID of the object, so it stays when
// others are added or deleted.
void NumberHearts(LevelDocument& document, const std::string& level);

// The heart that appears when Vexx has six jars. Nothing: there is none, or no link shows it
std::optional<Key> FindJarHeart(const LevelDocument& document);
// Adds it at this place, with its link. If there is a heart like that already, it is only moved.
Key PutJarHeart(LevelDocument& document, const Vector& position, unsigned gesture);

// A free place on flat ground near the middle of the map, for the start
Vector FindFloor(const MapFile& map, const World& world);
// How large a map from another program should become, so that Vexx fits in
float GuessScale(const MapFile& map);

// Something that the player should know before others play the level
struct Problem {
  enum class Weight { Error, Warning, Note };
  Weight weight;
  std::string text;
  std::vector<Key> keys; // that it is about
};
struct GroundHit {
  float distance;
  bool isBack; // the ray comes from inside of the ground
};
using HitGround = std::function<std::optional<GroundHit>(const Vector& from, const Vector& along)>;
// Of a level of the game, only what the player has changed is looked at.
std::vector<Problem> FindProblems(const LevelDocument& document, const HitGround& hit);

} // namespace vexxed::editor
