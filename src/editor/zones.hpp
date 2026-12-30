// Places that do something, and the ways between worlds. Each of these is one or more objects with the settings and links that the levels
// of the game give them.
#pragma once

#include "level_document.hpp"

#include <functional>
#include <string>
#include <vector>

namespace vexxed::editor {

constexpr char kBox[] = "data\\actors\\regions\\box\\box.atr", kCylinder[] = "data\\actors\\regions\\cylinder\\cylinder.atr",
               kHelper[] = "data\\actors\\devices\\dummyactor\\dummyactor.atr", // cannot be seen, only has links
               kStartPoint[] = "data\\actors\\devices\\jinxstartpoint\\jinxstartpoint.atr";

// How far the place of an object of this type is above its foot
using HeightOf = std::function<float(const std::string& type)>;

enum class Zone { Trigger, Water, Updraft, Death, Camera };
struct ZoneInfo {
  const char *name, *help;
};
const ZoneInfo& InfoOf(Zone zone);

struct NewZone {
  Zone zone = Zone::Trigger;
  Vector ground{};              // the middle of its floor
  Vector size{8, 4, 8};         // meters
  Vector toCamera{0, 0.4f, -1}; // for a camera: from Vexx to where it should be, as a direction
  float distance = 8;           // and how far
};
// Returns the new objects, the zone itself first
std::vector<Key> AddZone(LevelDocument& document, const NewZone& zone, unsigned gesture);

// An arch that leads to another level. `entrance`: the name of a start point there, or empty for the usual start
std::vector<Key> AddPortal(LevelDocument& document, const std::string& level, const std::string& entrance, const Vector& ground, float degrees, const HeightOf& height, unsigned gesture);
Key AddStartPoint(LevelDocument& document, const std::string& name, const Vector& ground, float degrees, unsigned gesture);
std::vector<std::string> StartPointsOf(const LevelDocument& document);
// Levels that a portal of the document leads to, as in CleanFileName
std::vector<std::string> LevelsBehind(const LevelDocument& document);

} // namespace vexxed::editor
