#include "setting_info.hpp"

#include "files/links.hpp" // SameName

#include <algorithm>
#include <iterator>

namespace vexxed::editor {
namespace {

// -- What can be chosen ---------------------------------------------------------------------------------------------------

// Bits of TYPE. Those for ordinary and small things are inferred from the objects that have them.
constexpr Choice kKindBits[] = {{8, "Vexx"}, {64, "Enemies"}, {32, "Creatures"}, {512, "Pickups"}, {4096, "The camera"}, {2, "The ground"}, {256, "Moving ground"}, {1, "Ordinary things"}, {1024, "Small things, such as grass"}, {128, "Zones"}};
// docs/notes/sound.md
constexpr Choice kMaterials[] = {{1 << 2, "Dirt"}, {1 << 3, "Grass"}, {1 << 4, "Metal"}, {1 << 5, "Sand"}, {1 << 6, "Snow"}, {1 << 7, "Something soft"}, {1 << 8, "Something wet and soft"}, {1 << 9, "Stone"}, {1 << 10, "Water"}, {1 << 11, "Wood"}, {1 << 12, "Ice"}};
constexpr Choice kSwitches[] = {{64, "Drawn"}, {128, "Solid"}, {1024, "Carries who stands on it"}, {2048, "Crushes Vexx"}, {16384, "Stands still, with its animation"}};
constexpr Choice kUses[] = {{1, "Can be carried"}, {2, "Can be used"}, {4, "Can be pushed"}};
constexpr Choice kCreatureFlags[] = {{8, "Stays near its place"}, {16, "Does not disappear when lost"}, {64, "Walks along way points"}, {128, "Does not die of falls"}};
constexpr Choice kMotionFlags[] = {{128, "Flies"}};
constexpr Choice kWidgetFlags[] = {{1, "Can be chosen"}, {2, "Place counts from the middle"}, {4, "Text comes in all languages"}};
constexpr Choice kUpdateFlags[] = {{1, "Always moves, however far away"}};
constexpr Choice kHarms[] = {{0, "He flinches"}, {1, "Squashed"}, {2, "Crushed, always kills"}, {3, "Frozen"}, {4, "Drowned"}, {5, "Quicksand"}, {6, "Lava"}, {7, "Fire"}, {8, "A fall"}, {9, "A fall, second kind"}, {10, "A shock"}};
constexpr Choice kPushes[] = {{0, "Not at all"}, {1, "A push"}, {2, "A push like wind or water"}, {3, "Moves what is inside"}, {4, "Sets the speed"}};
constexpr Choice kSinking[] = {{0, "Does not sink"}, {1, "Evenly"}, {2, "Faster and faster"}};
constexpr Choice kEntered[] = {{0, "Nothing"}, {1, "Starts on its path"}, {2, "Stops"}, {3, "Falls down"}, {4, "Comes back"}};
constexpr Choice kLeft[] = {{0, "Nothing"}, {1, "Stops"}, {2, "Starts on its path"}, {3, "Goes back to the start"}, {4, "Falls down"}, {5, "Comes back"}};
constexpr Choice kAcross[] = {{0, "Fills its place"}, {1, "Middle"}, {2, "Left"}, {3, "Right"}};
constexpr Choice kDown[] = {{0, "Fills its place"}, {1, "Middle"}, {2, "Top"}, {3, "Bottom"}};
constexpr Choice kCompare[] = {{0, "Is"}, {1, "Is not"}, {2, "Is less than"}, {3, "Is at most"}, {4, "Is more than"}, {5, "Is at least"}};
constexpr Choice kPressed[] = {{1, "Is pressed down"}, {2, "Comes up again"}};
constexpr Choice kHits[] = {{1, "With damage"}, {2, "Without damage"}};
constexpr Choice kChannels[] = {{0, "Place x"}, {1, "Place y (up)"}, {2, "Place z"}, {6, "Turn around x"}, {7, "Turn around y (up)"}, {8, "Turn around z"}, {15, "Size"}, {17, "Opacity"}};
constexpr Choice kChanges[] = {{0, "Becomes the value"}, {1, "Changes by the value"}, {2, "Is multiplied by the value"}};
constexpr Choice kCurves[] = {{0, "Even"}, {1, "Slow at both ends"}, {2, "Faster and faster"}, {3, "Slower and slower"}, {4, "Bounces at the end"}};
constexpr Choice kPathActions[] = {{16, "Starts"}, {8, "Stops"}, {32, "Starts or stops"}, {256, "Turns back"}, {1024, "Goes on to the point"}, {2048, "Jumps to the point"}, {2, "Takes the other path"}, {4, "Leaves its path"}};
constexpr Choice kCounts[] = {{0, "Becomes the number"}, {1, "Goes up by the number"}, {2, "Changes between 0 and 1"}, {3, "Is held"}, {4, "Is let go"}};
constexpr Choice kTimes[] = {{0, "Starts with these seconds"}, {1, "Stops"}, {2, "Gets longer"}, {3, "Gets shorter"}, {4, "Lasts at least so long"}, {5, "Lasts at most so long"}};
constexpr Choice kLevelActions[] = {{1, "Go there"}, {128, "Go there and leave all levels"}, {16, "Lay it over this level"}, {64, "Load it in the background"}};
constexpr Choice kSoundActions[] = {{1, "Play"}, {2, "Stop"}, {4, "Pause"}, {8, "Go on"}, {16, "Forget"}, {32, "Change the volume"}, {64, "Change the pitch"}, {128, "Change the side"}};
constexpr Choice kSaves[] = {{0, "Becomes the number"}, {1, "Goes up by the number"}, {2, "Is set back"}};

// -- Settings of objects --------------------------------------------------------------------------------------------------

constexpr SettingInfo Bits(const char* name, const char* label, const char* help, std::span<const Choice> choices, const char* none = "Nothing") {
  return {name, label, help, false, true, 0, Show::Bits, choices, none};
}
constexpr SettingInfo One(const char* name, const char* label, const char* help, std::span<const Choice> choices) { return {name, label, help, false, true, 0, Show::Choice, choices}; }
constexpr SettingInfo Switch(const char* name, const char* label, const char* help, bool isAddable = false) { return {name, label, help, isAddable, true, 0, Show::Switch}; }
constexpr SettingInfo Color(const char* name, const char* label, const char* help) { return {name, label, help, false, true, 0, Show::Color}; }

// The meanings are those of the port, which has them from Vexx Decompiled: level_effects.cpp, level.cpp, platform.cpp, level_harms.cpp,
// region_push.hpp, camera_shots.cpp, shadows.cpp, widgets.cpp and creature_settings.cpp, and for the drawing distances Actor.cpp and Prop.cpp.
constexpr SettingInfo kSettings[] = {
    {"A_ALP", "Opacity", "0 cannot be seen, 1 is solid", true, false, 1},
    {"A_HIF", "Saved in", "The list of saved values that remembers this object"},
    {"A_HII", "Saved as number", "Its place in that list. Two objects with the same place share it: when one is taken, so is the other"},
    {"A_MDD", "Drawn up to", "It is not drawn beyond this distance. -1: always", true, false, 100},
    {"A_NDD", "Begins to fade at", "It begins to fade at this distance", true, false, 60},
    Bits("A_MT", "Made of", "Decides how steps on it sound", kMaterials, "Not said"),
    Bits("A_SON", "Turned on", "What is on from the start, even if the type says otherwise", kSwitches),
    Bits("A_SOFF", "Turned off", "What is off from the start, even if the type says otherwise", kSwitches),
    Bits("A_FL", "Use", "What Vexx can do with it", kUses),
    {"A_RNF", "Drawing flags", "What this number does is not known. It is best left as it is"},
    {"A_SHL", "Length of the shadow", "In meters. 0: no shadow"},
    {"A_SHW", "Width of the shadow", "In meters"},
    {"A_SHH", "Shadow reaches down", "How far below it the ground may be, in meters"},
    {"A_SHS", "Shadow far below", "How large the shadow is at that distance. 1: as large as directly below it"},
    {"AU_D", "Active within", "It only moves when Vexx is this near. -1: always", true, false, 60},
    Bits("AU_F", "Active", "Whether it also moves when Vexx is far away", kUpdateFlags, "Only when Vexx is near"),
    Bits("COLLIDES", "Stopped by", "The kinds of objects that it cannot pass", kKindBits),
    Bits("TOUCHES", "Feels", "The kinds of objects that it notices without stopping them", kKindBits),
    Bits("IGNORES", "Passes through", "The kinds of objects that do not count for it", kKindBits),
    Bits("TYPE", "Kinds", "The kinds that it belongs to. Others look for them", kKindBits),
    {"COUNTERS", "Counters", "How many counters its links can use"},
    {"ELASTICITY", "Bounce", "0 stops, 1 bounces back completely"},
    {"FRICTION", "Friction", "0 is like ice, 1 is normal", true, false, 1},
    {"GRAVITY", "Gravity", "1 is normal, 0 floats", true, false, 1},
    {"HEALTH", "Health", "", true, false, 1},
    {"MAXHEALTH", "Most health", ""},
    {"HIDE", "Hidden for", "Seconds from the start. -1: until a link shows it, 0: not hidden", true, false, -1},
    {"HOLD", "Held for", "Seconds from the start in which it stays at its place. -1: until a link lets it go"},
    {"INTE", "Vexx looks at it from", "0: never", true, false, 5},
    Switch("INVISIBLE", "Invisible", "It is there, but cannot be seen", true),
    Switch("ISWORLD", "Part of the world", "Solid like the ground", true),
    {"NAME", "Name", "Only for you, and for links that look for a name"},
    {"MASS", "Weight", "Vexx weighs 25", true, false, 1},
    {"MINDAMAGE", "Least damage", "A weaker blow does nothing"},
    {"P_MD", "Scenery drawn up to", "It is gone beyond this distance"},
    {"P_ND", "Scenery fades from", "It begins to fade at this distance"},
    {"P_FL", "Flags of the scenery", "What this number does is not known. It is best left as it is"},
    {"PATHID", "Path", "The ID of the path that it follows"},
    Switch("RELROT", "Turns on its own axes", "Off: around the axes of the level"),
    {"SPINX", "Seconds a turn, x", "For one full turn. 0: it does not turn. Less than 0: the other way", true, false, 10},
    {"SPINY", "Seconds a turn, y (up)", "For one full turn. 0: it does not turn. Less than 0: the other way", true, false, 10},
    {"SPINZ", "Seconds a turn, z", "For one full turn. 0: it does not turn. Less than 0: the other way", true, false, 10},
    Switch("TURNON", "On at the start", "Else a link must turn it on"),

    // Platforms
    One("SAGTYPE", "How it sinks", "What the platform does under a weight", kSinking),
    {"MAXSAG", "Sinks by", "So far a platform goes down under Vexx, in meters", true, false, 0.2f},
    {"SAGTIME", "Seconds to sink", ""},
    {"SAGRT", "Seconds to come back", "0: it stays down"},
    {"SAGRD", "Waits at the bottom", "Seconds before it comes back"},
    {"SAGMASS", "Weight to sink fully", "Vexx weighs 25. 0: any weight is enough"},
    {"SAGMINS", "Sinks from this speed", "He must land at least so fast, as on a button. 0: always"},
    {"OVERSAG", "Sinks deeper at first", "So much more, before it comes back a little"},
    One("EMBARKS", "When he steps on it", "What the platform does then", kEntered),
    {"EMBARKDELAY", "Waits before that", "Seconds after he has stepped on it"},
    One("DISEMBARKS", "When he steps off it", "What the platform does then", kLeft),
    {"DISEMBARKDELAY", "Waits before this", "Seconds after he has stepped off it"},

    // What hurts
    Bits("AD_TY", "Hurts", "The kinds of objects that it hurts", kKindBits, "Nobody"),
    {"AD_TD", "Damage by touching", "Vexx has 6 points of health. Below 0 it heals"},
    {"AD_ED", "Damage on coming in", "Once, for a zone. Below 0 it heals"},
    Switch("AD_TI", "Damage is per second", "Off: all of it at each touch"),
    {"AD_RT", "Seconds between hits", ""},
    One("AD_DK", "Kind of damage", "How Vexx is hurt", kHarms),

    // Zones that push, and water
    Bits("R_AT", "Pushes", "The kinds of objects that the zone pushes", kKindBits, "Nobody"),
    Bits("R_TT", "Notices", "The kinds of objects that start its links when they come in", kKindBits),
    {"DENSITY", "Density", "Of water about 1"},
    {"DRAG", "Drag", "How much it slows down what is inside"},
    One("LINEAREFFECT", "How it pushes", "What the zone does with the three numbers for x, y and z", kPushes),
    {"LINEARFIELDX", "Pushes along x by", "Less than 0: the other way"},
    {"LINEARFIELDY", "Pushes up by", "Less than 0: down. This is the strength of an updraft"},
    {"LINEARFIELDZ", "Pushes along z by", "Less than 0: the other way"},
    {"LINEARRAMPX", "More along x by", "For each meter of distance"},
    {"LINEARRAMPY", "More upwards by", "For each meter of distance"},
    {"LINEARRAMPZ", "More along z by", "For each meter of distance"},
    Switch("LINEARISRELATIVE", "On its own axes", "On: a turned zone pushes in its own direction. Off: along those of the level"),

    // Cameras
    {"MAXSTRENGTH", "Strength of the view", "0: does nothing, 1: the view is all its own"},
    {"TIMETOREACHMAXSTRENGTH", "Seconds to begin", "Until the view is all its own. 0: at once, as a cut"},
    {"TIMETOTURNOFF", "Seconds to end", "Until it has given the view back. Below 0: at once, as a cut"},
    Switch("AFFECTSTARGET", "Moves its target", "On: it also decides where the camera looks. Off: only where the camera is"),
    Switch("CINEMATICPRIORITY", "Before other cameras", ""),
    Switch("PREVENTUSERCAMERACONTROL", "Player cannot turn it", "The view stays as it is, whatever the player does"),
    {"TURNBACKONCOUNTDOWN", "Takes it back after", "Seconds after the player has turned it"},

    // Creatures
    {"LED", "Leash", "So far an enemy goes away from its place", true, false, 20},
    {"LEDI", "Leash grows by", "So much longer when the enemy is most excited, such as while it fights"},
    {"CCCDD", "Goes down steps of", "It turns around where the ground is lower than this, in meters. 0: the usual depth"},
    Bits("CF", "Habits", "What the enemy does", kCreatureFlags),
    Bits("SMTYPE", "Way of moving", "", kMotionFlags),
    {"CPBB", "Throws Vexx back", "How strongly, when it hits him"},
    {"CPBU", "Throws Vexx up", "How strongly, when it hits him"},

    // Lights
    {"LIGHTINTENSITY", "Strength of the light", ""},
    Color("LIGHTCOLOR", "Color of the light", ""),
    Switch("DYNAMICONLY", "Only for characters", ""),

    // Texts and pictures on the screen
    {"W_T", "Text", "The words themselves"},
    {"W_TMF", "Text from the file", "The list of texts in all languages"},
    {"W_TMN", "Text number", "Its place in that list"},
    {"W_BM", "Picture", "Its file"},
    {"W_FON", "Font", "Its file. Empty: the usual one"},
    {"W_FSX", "Width of the letters", "1 is normal"},
    {"W_FSY", "Height of the letters", "1 is normal"},
    Color("W_FC", "Letters, upper color", "Black: not set"),
    Color("W_FBC", "Letters, lower color", "The color changes from the upper to the lower one. Black: not set"),
    {"W_DSX", "Letters, shadow right", "How far to the right it is"},
    {"W_DSY", "Letters, shadow down", "How far down it is"},
    Color("W_DSC", "Letters, shadow color", ""),
    Color("W_BC", "Color behind it", ""),
    {"W_BA", "Opacity behind it", "0: nothing is behind it, 1: solid"},
    One("W_XLAY", "Place across", "Where the text or picture is in its box", kAcross),
    One("W_YLAY", "Place up and down", "Where the text or picture is in its box", kDown),
    Bits("W_SP", "Screen settings", "", kWidgetFlags),

    // Points of a path
    {"TENSION", "Tension of the curve", ""},
    {"TIME", "Seconds to get here", ""},
    {"STOPTIME", "Waits here for", "Seconds"},
    {"BIAS", "Leaning of the curve", "To the point before or after it"},
    {"CONTINUITY", "Curve, smoothness", "0: smooth"},
    Switch("STARTATCLOSESTNODE", "Fixed places", "On: its points are places in the level. Off: only the way from one to the next counts"),
    Switch("USEROTATION", "Turns objects", "Objects turn as its points do"),
    Switch("USESCALE", "Scales objects", "Not used on the GameCube"),
    Switch("NORMALIZE", "Even speed", "Not used on the GameCube"),
};

// -- Parameters of causes and events --------------------------------------------------------------------------------------

struct Parameter {
  std::string_view links; // the kinds that have it, with | between them. Empty: all
  SettingInfo info;
};

constexpr std::string_view kSomebody = "Entered|Exited|Embarked by|Disembarked by|Collided";

// docs/notes/links.md
constexpr Parameter kParameters[] = {
    {kSomebody, Bits("TYPES", "Who", "Any of these", kKindBits, "Anybody")},
    {kSomebody, {"S", "Only of this type", "The file of the type. Empty: all"}},
    {kSomebody, {"N", "Only with this name", "Empty: all"}},
    {"Platform", One("C", "The platform", "", kPressed)},
    {"JHit", {"ATTA", "Only these attacks", "The numbers of the attacks, added up. 0: any"}},
    {"JHit", Bits("KIND", "Only hits", "", kHits, "Of any kind")},
    {"JHit", {"OVER", "Before other links", "2: other links for hits do not happen then"}},
    {"Counter|CounterE", {"N", "Which counter", "From 1"}},
    {"Counter", One("C", "The counter", "", kCompare)},
    {"Counter|CounterE", {"V", "Number", ""}},
    {"Counter", One("OC", "Before, it", "Compares the number that it had before", kCompare)},
    {"Counter", {"OV", "Number before", ""}},
    {"PathArrive|PathDepart", {"NODE", "Point", "From 1. 0: any, -1: the last"}},
    {"PathArrive|PathDepart", {"PN", "Only on this path", "Its name. Empty: any"}},
    {"Name|Name.", {"NAME", "Word", "The same in the event that sends it and in the cause that waits for it"}},
    {"History|Hist", {"HSTF", "Saved in", "The list of saved values"}},
    {"History|Hist", {"ITM", "Saved as number", "Its place in that list"}},
    {"History", One("COMP", "The saved number", "", kCompare)},
    {"History|Hist", {"VAL", "Number", ""}},
    {"History", Switch("IOS", "Not at the start", "Off: it also happens at the start if the saved number already fits")},
    {"Hist", One("FNC", "The saved number", "", kSaves)},

    {"ChCh", One("APP", "It", "How the value is used", kChanges)},
    {"ChCh", One("TACH", "What changes", "", kChannels)},
    {"ChCh", {"V", "Value", "Meters for a place, degrees for a turn. For the opacity 0 cannot be seen, 1 is solid"}},
    {"ChCh", {"RV", "Left to chance", "So much more or less than the value"}},
    {"ChCh", {"M", "Times a calculation", "Which number of the calculator of the level. 0: none"}},
    {"ChCh", Switch("T", "The value is per second", "")},
    {"ChCh", {"MIN", "Not below", "Only counts if it is less than \"Not above\""}},
    {"ChCh", {"MAX", "Not above", "Only counts if it is more than \"Not below\""}},
    {"ChCh", {"TIME", "Takes", "Seconds. 0: at once"}},
    {"ChCh", One("C", "Way of moving", "", kCurves)},
    {"ChCh", {"CVM", "How much it bounces", "For \"Bounces at the end\""}},
    {"Hide", {"T", "For so long", "Seconds. -1: for ever"}},
    {"Path", Bits("DO", "It", "", kPathActions)},
    {"Path", {"NODE", "Point", "From 1. -1: the last. For what goes to a point"}},
    {"Path", {"NEW", "Other path", "For \"Takes the other path\""}},
    {"CounterE", One("A", "The counter", "", kCounts)},
    {"Timer", One("A", "The timer", "", kTimes)},
    {"Timer", {"T", "Seconds", ""}},
    {"Level", Bits("DO", "What to do", "", kLevelActions)},
    {"Level", {"LN", "Level", "Its file"}},
    {"Level", {"EN", "Entrance", "The name of the start point there"}},
    {"Level", Switch("F", "Saves the game", "")},
    {"Screen flash", {"TIME", "Stays for", "Seconds"}},
    {"Screen flash", {"RED", "Red", "0 to 1"}},
    {"Screen flash", {"GREEN", "Green", "0 to 1"}},
    {"Screen flash", {"BLUE", "Blue", "0 to 1"}},
    {"Screen flash", {"ALPHA", "Strength", "0: nothing, 1: covers the picture"}},
    {"Screen flash", {"FADEINTIME", "Seconds to come", ""}},
    {"Screen flash", {"FADEOUTTIME", "Seconds to go", ""}},
    {"Screen flash|Screen shake", {"RADIUS", "Only this near", "In meters. 0: everywhere"}},
    {"Screen shake", {"TIME", "Shakes for", "Seconds"}},
    {"Screen shake", {"MAGNITUDE", "Strength", ""}},
    {"Screen shake", {"EDGEMAGNITUDE", "Strength at the edge", "At the distance \"Only this near\""}},
    {"Play sound", Bits("A", "What to do", "", kSoundActions)},
    {"Play sound", {"SOUNDFILE", "Sound", "S= and its number"}},
    {"Play sound", {"DV", "Heard within", "In meters. -1: everywhere"}},
    {"Set", Bits("ON", "Turns on", "", kSwitches)},
    {"Set", Bits("OFF", "Turns off", "", kSwitches)},
    {"", {"ED", "Waits before", "Seconds until it happens"}},
};

bool HasKind(std::string_view links, std::string_view link) {
  if (links.empty())
    return true;
  while (!links.empty()) {
    const std::size_t end = links.find('|');
    if (SameName(links.substr(0, end), link))
      return true;
    links = end == links.npos ? std::string_view() : links.substr(end + 1);
  }
  return false;
}

} // namespace

const SettingInfo* FindSetting(std::string_view name, std::string_view link) {
  if (!link.empty()) {
    const auto found = std::find_if(std::begin(kParameters), std::end(kParameters), [&](const Parameter& one) { return SameName(one.info.name, name) && HasKind(one.links, link); });
    if (found != std::end(kParameters))
      return &found->info;
    // Events for the screen have the names of the settings. All others only share letters with them.
    if (name.size() < 2 || !SameName(name.substr(0, 2), "w_"))
      return nullptr;
  }
  const auto found = std::find_if(std::begin(kSettings), std::end(kSettings), [&](const SettingInfo& one) { return SameName(one.name, name); });
  return found == std::end(kSettings) ? nullptr : &*found;
}

std::vector<SettingInfo> AddableSettings() {
  std::vector<SettingInfo> out;
  std::copy_if(std::begin(kSettings), std::end(kSettings), std::back_inserter(out), [](const SettingInfo& one) { return one.isAddable; });
  return out;
}

std::string DescribeValue(const SettingInfo& info, long long value) {
  if (info.show == Show::Choice) {
    const auto found = std::find_if(info.choices.begin(), info.choices.end(), [&](const Choice& one) { return one.value == value; });
    return found == info.choices.end() ? "Number " + std::to_string(value) : found->label;
  }
  if (info.show != Show::Bits)
    return std::to_string(value);
  std::string out;
  for (const Choice& one : info.choices) {
    if ((value & one.value) == 0)
      continue;
    out += (out.empty() ? "" : ", ") + std::string(one.label);
    value &= ~one.value;
  }
  if (value != 0)
    return (out.empty() ? "Number " : out + " + ") + std::to_string(value);
  return out.empty() ? info.none : out;
}

} // namespace vexxed::editor
