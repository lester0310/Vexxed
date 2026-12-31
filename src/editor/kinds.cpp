#include "kinds.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace vexxed::editor {
namespace {

constexpr KindInfo kInfos[kKinds] = {
    {"Enemies", {255, 120, 120}, false},   {"Bosses", {255, 80, 160}, false},   {"Characters", {255, 170, 120}, false},
    {"Pickups", {255, 214, 92}, false},    {"Platforms", {120, 200, 255}, false}, {"Own models", {120, 235, 205}, false}, {"Scenery", {130, 210, 130}, false},
    {"Devices", {190, 170, 255}, false},   {"Triggers", {255, 160, 60}, true},  {"Cameras", {110, 230, 230}, true},
    {"Lights", {255, 245, 170}, true},     {"Sounds", {170, 190, 255}, true},   {"Start points", {110, 255, 140}, true},
    {"Paths", {255, 130, 230}, true},      {"Screen and text", {180, 190, 205}, true}, {"Other", {200, 200, 200}, false},
};

// The first that fits counts, so a special place comes before the folder that it is in.
constexpr std::pair<std::string_view, Kind> kPlaces[] = {
    {"data\\actors\\custom\\", Kind::Own},
    {"startpoint", Kind::Start}, {"\\jinx\\", Kind::Start}, {"\\effectors\\camera", Kind::Camera}, {"\\proximitymonitor", Kind::Trigger},
    {"\\linemonitor", Kind::Trigger}, {"\\creatures_boss_characters\\", Kind::Boss}, {"\\creatures_main_characters\\", Kind::Character},
    {"\\cinema_actors\\", Kind::Character}, {"\\actors\\creatures\\", Kind::Enemy}, {"\\pickups\\", Kind::Pickup},
    {"\\platforms\\", Kind::Platform}, {"\\regions\\", Kind::Trigger}, {"\\props_", Kind::Prop}, {"\\particle_props\\", Kind::Prop},
    {"\\fluids\\", Kind::Prop}, {"\\atmosphere_sky\\", Kind::Other}, {"\\level_specific\\", Kind::Prop}, {"\\lights\\", Kind::Light},
    {"\\sound_actors\\", Kind::Sound}, {"\\widgets\\", Kind::Screen}, {"\\frontend\\", Kind::Screen}, {"\\devices\\", Kind::Device},
    {"\\effectors\\", Kind::Device},
};

} // namespace

const KindInfo& InfoOf(Kind kind) { return kInfos[static_cast<std::size_t>(kind)]; }

Kind KindOf(std::string_view type) {
  const auto found = std::find_if(std::begin(kPlaces), std::end(kPlaces), [&](const auto& place) { return type.find(place.first) != type.npos; });
  return found == std::end(kPlaces) ? Kind::Other : found->second;
}

std::string LabelOf(std::string_view type) {
  std::string out(type.substr(type.find_last_of("\\/") + 1));
  out = out.substr(0, out.find_last_of('.'));
  std::replace(out.begin(), out.end(), '_', ' ');
  return out;
}

} // namespace vexxed::editor
