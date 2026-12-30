#include "kinds.hpp"

#include "files/links.hpp" // SameName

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

// The meanings are those of level_effects.cpp, level.cpp and creature_settings.cpp, and for the drawing distances of Actor.cpp and
// Prop.cpp of Vexx Decompiled.
constexpr SettingInfo kSettings[] = {
    {"A_ALP", "Opacity", "0 cannot be seen, 1 is solid", true, false, 1},
    {"A_HIF", "Saved in", "The list of saved values that remembers this object"},
    {"A_HII", "Saved as number", "Its place in that list. Two objects with the same place share it: when one is taken, so is the other"},
    {"A_MDD", "Farthest drawing distance", "It is not drawn beyond this distance. -1: always", true, false, 100},
    {"A_NDD", "Usual drawing distance", "It begins to fade at this distance", true, false, 60},
    {"A_MT", "Made of", "A sum of bits for what the surface is made of"},
    {"AU_D", "Active within", "It only moves when Vexx is this near. -1: always", true, false, 60},
    {"COLLIDES", "Stopped by", "A sum of bits: the kinds of objects that it cannot pass"},
    {"TOUCHES", "Feels", "A sum of bits: the kinds of objects that it notices without stopping them"},
    {"IGNORES", "Passes through", "A sum of bits: the kinds of objects that do not count for it"},
    {"TYPE", "Kinds", "A sum of bits: the kinds that it belongs to"},
    {"COUNTERS", "Counters", "How many counters its links can use"},
    {"ELASTICITY", "Bounce", "0 stops, 1 bounces back completely"},
    {"FRICTION", "Friction", "0 is like ice, 1 is normal", true, false, 1},
    {"GRAVITY", "Gravity", "1 is normal, 0 floats", true, false, 1},
    {"HEALTH", "Health", "", true, false, 1},
    {"MAXHEALTH", "Most health", ""},
    {"HIDE", "Hidden for", "Seconds from the start. -1: until a link shows it, 0: not hidden", true, false, -1},
    {"HOLD", "Held for", "Seconds"},
    {"INTE", "Vexx looks at it within", "0: never", true, false, 5},
    {"INVISIBLE", "Invisible", "1: it is there, but cannot be seen", true, true, 0},
    {"ISWORLD", "Part of the world", "1: solid like the ground", true, true, 0},
    {"LED", "Leash", "So far an enemy goes away from its place", true, false, 20},
    {"MASS", "Weight", "", true, false, 1},
    {"MAXSAG", "Sinks by", "So far a platform goes down under Vexx", true, false, 0.2f},
    {"MINDAMAGE", "Least damage", "A weaker blow does nothing"},
    {"P_MD", "Farthest distance of the scenery", "It is gone beyond this distance"},
    {"P_ND", "Near distance of the scenery", "It begins to fade at this distance"},
    {"PATHID", "Path", "The ID of the path that it follows"},
    {"R_AT", "Pushes", "A sum of bits: the kinds of objects that the region pushes"},
    {"DENSITY", "Density", "Of water about 1"},
    {"DRAG", "Drag", "How much it slows down what is inside"},
    {"SPINX", "Seconds for a turn around x", "0: it does not turn. Less than 0: the other way", true, false, 10},
    {"SPINY", "Seconds for a turn around y", "0: it does not turn. Less than 0: the other way", true, false, 10},
    {"SPINZ", "Seconds for a turn around z", "0: it does not turn. Less than 0: the other way", true, false, 10},
    {"TURNON", "On at the start", "1: yes"},
    {"TENSION", "Tension of the curve", ""},
    {"TIME", "Seconds to get here", ""},
    {"STOPTIME", "Waits here for", "Seconds"},
    {"BIAS", "Leaning of the curve", "To the point before or after it"},
    {"CONTINUITY", "Smoothness of the curve", "0: smooth"},
    {"STARTATCLOSESTNODE", "Fixed places", "1: its points are places in the level. 0: only the way from one to the next counts"},
    {"USEROTATION", "Turns objects", "1: objects turn as its points do"},
    {"USESCALE", "Scales objects", "Not used on the GameCube"},
    {"NORMALIZE", "Even speed", "Not used on the GameCube"},
    {"TARGETID", "Goes to", "The ID of the object that gets this event"},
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

const SettingInfo* FindSetting(std::string_view name) {
  const auto found = std::find_if(std::begin(kSettings), std::end(kSettings), [&](const SettingInfo& one) { return SameName(one.name, name); });
  return found == std::end(kSettings) ? nullptr : &*found;
}

std::vector<SettingInfo> AddableSettings() {
  std::vector<SettingInfo> out;
  std::copy_if(std::begin(kSettings), std::end(kSettings), std::back_inserter(out), [](const SettingInfo& one) { return one.isAddable; });
  return out;
}

} // namespace vexxed::editor
