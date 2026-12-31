#include "zones.hpp"

#include "link_parts.hpp"
#include "world_objects.hpp"

#include "files/links.hpp" // SameName
#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr char kPond[] = "data\\actors\\fluids\\world2_pond\\world2_pond.atr", kCameraVector[] = "data\\actors\\effectors\\cameravector\\cameravector.atr",
               kArch[] = "data\\actors\\devices\\sundial\\sundialportalwitharch\\sundialportalwitharch.atr";
constexpr int kVexxComes = 8, kCameraComes = 4096;
constexpr float kDegrees = 180 / std::numbers::pi_v<float>;

TextNode Came(const char* cause, int kinds) { return CausePart(cause, {WholePart("TYPES", kinds), WordPart("S", ""), WordPart("N", "")}); }

TextNode NewRegion(const char* type, const char* name, const NewZone& zone) {
  TextNode out = NewObject(type, name, zone.ground + Vector{0, zone.size[1] / 2, 0});
  SetVector(out, "SCALE", zone.size);
  return out;
}

// The picture changes while the camera is in the water.
TextNode WaterPicture(const char* cause, bool isOn) {
  std::vector<TextNode> parts = {WholePart("A", isOn ? 1 : 2), NumberPart("C", isOn ? 8224330 : 16744200)}; // blue, in the first case
  if (isOn) {
    parts.push_back(NumberPart("RS", 0.5));
    parts.push_back(NumberPart("WS", 0.5));
  }
  return LinkPart(Came(cause, kCameraComes), {EventPart("PostWW", 0, std::move(parts))});
}

std::vector<Key> AddWater(LevelDocument& document, const NewZone& zone, unsigned gesture) {
  TextNode water = NewRegion(kBox, "Water", zone);
  for (const auto& [name, value] : {std::pair("DRAG", 2.0), std::pair("DENSITY", 1.0), std::pair("GRAVITY", 1.0), std::pair("FRICTION", 0.5), std::pair("ELASTICITY", 0.5)})
    SetNumber(water, name, value);
  AddLink(water, WaterPicture("Entered", true));
  AddLink(water, WaterPicture("Exited", false));
  // Only its surface can be seen. It is 1 m wide in its file.
  TextNode surface = NewObject(kPond, "Water surface", zone.ground + Vector{0, zone.size[1], 0});
  SetVector(surface, "SCALE", {zone.size[0], std::max(zone.size[0], zone.size[2]), zone.size[2]});
  for (const auto& [name, value] : {std::pair("TESSELATION", 48.0), std::pair("VISCOSITY", 0.05), std::pair("PERTURBATION", 0.0005), std::pair("A_ALP", 0.6), std::pair("A_NDD", -1.0),
                                    std::pair("A_MDD", -1.0), std::pair("AU_D", -1.0)})
    SetNumber(surface, name, value);
  const Key first = document.Add(std::move(water), "Add water", gesture);
  return {first, document.Add(std::move(surface), "Add water", gesture)};
}

std::vector<Key> AddCamera(LevelDocument& document, const NewZone& zone, unsigned gesture) {
  // The camera is behind the object: against its own z axis, and as far away as it is long.
  const Vector way = Direction(zone.toCamera, {0, 0, -1});
  TextNode camera = NewObject(kCameraVector, "Camera direction", zone.ground + Vector{0, zone.size[1] / 2, 0});
  SetVector(camera, "ROT", {std::asin(std::clamp(way[1], -1.0f, 1.0f)) * kDegrees, std::atan2(-way[0], -way[2]) * kDegrees, 0});
  SetVector(camera, "SCALE", {1, 1, zone.distance});
  SetNumber(camera, "TIMETOREACHMAXSTRENGTH", 1);
  SetNumber(camera, "TIMETOTURNOFF", 1);
  const Key direction = document.Add(std::move(camera), "Add a camera zone", gesture);
  const long long id = IdOf(*document.Find(direction));
  TextNode region = NewRegion(kBox, "Camera zone", zone);
  AddLink(region, LinkPart(Came("Entered", kVexxComes), {EventPart("Turn on", id)}));
  AddLink(region, LinkPart(Came("Exited", kVexxComes), {EventPart("Turn off", id)}));
  return {document.Add(std::move(region), "Add a camera zone", gesture), direction};
}

} // namespace

const ZoneInfo& InfoOf(Zone zone) {
  static constexpr ZoneInfo kInfos[] = {
      {"Trigger zone", "Cannot be seen. Its links tell what happens when Vexx comes in or leaves"},
      {"Water", "Vexx swims in it. Its surface is a second object"},
      {"Updraft", "Air that carries Vexx up. For a stronger one, change \"Pushes up by\" at the right"},
      {"Death zone", "Vexx dies when he comes in"},
      {"Camera zone", "While Vexx is in it, the camera looks at him from the direction where you look now"},
  };
  return kInfos[static_cast<std::size_t>(zone)];
}

std::vector<Key> AddZone(LevelDocument& document, const NewZone& zone, unsigned gesture) {
  switch (zone.zone) {
  case Zone::Water: return AddWater(document, zone, gesture);
  case Zone::Camera: return AddCamera(document, zone, gesture);
  case Zone::Updraft: {
    TextNode air = NewRegion(kCylinder, "Updraft", zone);
    SetSetting(air, TextNode::Whole("LINEAREFFECT", 1, 2));
    SetNumber(air, "LINEARFIELDY", 20);
    return {document.Add(std::move(air), "Add an updraft", gesture)};
  }
  case Zone::Death: {
    TextNode death = NewRegion(kBox, "Death zone", zone);
    SetSetting(death, TextNode::Whole("AD_TY", kVexxComes, 2));
    SetSetting(death, TextNode::Whole("AD_DK", 8, 2));
    SetNumber(death, "AD_TD", 1000);
    return {document.Add(std::move(death), "Add a death zone", gesture)};
  }
  case Zone::Trigger: break;
  }
  return {document.Add(NewRegion(kBox, "Trigger zone", zone), "Add a trigger zone", gesture)};
}

std::vector<Key> AddPortal(LevelDocument& document, const std::string& level, const std::string& entrance, const Vector& ground, float degrees, const HeightOf& height, unsigned gesture) {
  constexpr Vector kOpening{1.6f, 2, 0.8f};
  constexpr float kStep = 0.45f; // of the arch, on which Vexx stands
  TextNode arch = NewObject(kArch, "Portal", ground + Vector{0, height(kArch), 0});
  SetVector(arch, "ROT", {0, degrees, 0});
  TextNode door = NewObject(kBox, "Portal zone", ground + Vector{0, kStep + kOpening[1] / 2, 0});
  SetVector(door, "ROT", {0, degrees, 0});
  SetVector(door, "SCALE", kOpening);
  // First the picture becomes black, as at the doors of the game.
  AddLink(door, LinkPart(Came("Entered", kVexxComes),
                         {EventPart("Screen flash", 0, {NumberPart("TIME", 0.5), NumberPart("RED", 0), NumberPart("GREEN", 0), NumberPart("BLUE", 0), NumberPart("ALPHA", 1),
                                                        NumberPart("FADEINTIME", 0.4), NumberPart("FADEOUTTIME", 0.5), NumberPart("RADIUS", 0)}),
                          EventPart("Level", 0, {WholePart("DO", 1), WordPart("LN", "$\\" + level), WordPart("EN", entrance), WholePart("F", 0), WholePart("TY", 0), WholePart("SU", 0)}, 0.5)}));
  const Key first = document.Add(std::move(door), "Add a portal", gesture);
  return {first, document.Add(std::move(arch), "Add a portal", gesture)};
}

Key AddStartPoint(LevelDocument& document, const std::string& name, const Vector& ground, float degrees, unsigned gesture) {
  TextNode point = NewObject(kStartPoint, name, ground + Vector{0, kVexxMiddle, 0});
  SetVector(point, "ROT", {0, degrees, 0});
  return document.Add(std::move(point), "Add a start point", gesture);
}

std::vector<std::string> StartPointsOf(const LevelDocument& document) {
  std::vector<std::string> out;
  for (const Entry& entry : document.All())
    if (IsObject(*entry.node) && TypeOf(*entry.node) == kStartPoint)
      out.push_back(NameOf(*entry.node));
  return out;
}

std::vector<std::string> LevelsBehind(const LevelDocument& document) {
  std::vector<std::string> out;
  for (const Entry& entry : document.All())
    VisitNamed(*entry.node, "ln", [&](const TextNode& part) {
      std::string level = part.IsText() ? CleanFileName(part.Text()) : "";
      if (level.starts_with("$\\")) // the folder of the game
        level.erase(0, 2);
      if (!level.empty() && std::find(out.begin(), out.end(), level) == out.end())
        out.push_back(std::move(level));
    });
  return out;
}

} // namespace vexxed::editor
