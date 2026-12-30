#include "link_parts.hpp"

#include "files/links.hpp" // SameName

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

namespace vexxed::editor {
namespace {

void SetParts(TextNode& group, std::vector<TextNode> parts) { group = TextNode::Group(group.name, std::move(parts), group.depth); }

void SetDepth(TextNode& node, int depth) {
  node.depth = static_cast<std::uint8_t>(depth);
  for (TextNode& part : node.parts)
    SetDepth(part, depth + 1);
}

TextNode Named(const char* name, const char* text, std::vector<TextNode> parts) {
  TextNode out = TextNode::Group(name, std::move(parts), 0);
  out.head = static_cast<std::uint8_t>((out.head & ~0x1F) | TextNode::kNamedGroup);
  out.text = text;
  return out;
}

constexpr long long kIsVexx = 8, kIsCamera = 4096, kIsEnemy = 64; // of the setting TYPE, for the causes about somebody who comes

std::string Short(double number) {
  char text[32];
  std::snprintf(text, sizeof text, "%.4g", number);
  return text;
}

std::string WhoIs(const TextNode& cause) {
  const auto kinds = static_cast<long long>(NumberOf(cause, "types"));
  const std::string name = WordsOf(cause, "n");
  if (!name.empty())
    return "\"" + name + "\"";
  return kinds == 0 ? "Anything" : kinds == kIsVexx ? "Vexx" : kinds == kIsCamera ? "The camera" : kinds == kIsEnemy ? "An enemy" : kinds == (kIsVexx | kIsEnemy) ? "Vexx or an enemy" : "Something";
}

std::string Compared(int how) {
  constexpr const char* kWords[] = {"", "not ", "less than ", "at most ", "more than ", "at least "};
  return how >= 0 && how < 6 ? kWords[how] : "";
}

std::string DescribeChange(const TextNode& event) {
  const int channel = static_cast<int>(NumberOf(event, "tach")), how = static_cast<int>(NumberOf(event, "app"));
  constexpr const char* kAxes[] = {"x", "y", "z"};
  std::string what = "Changes number " + std::to_string(channel);
  if (channel >= 0 && channel < 3)
    what = std::string(how == 1 ? "Moves along " : "Goes to ") + kAxes[channel];
  else if (channel >= 6 && channel < 9)
    what = std::string("Turns around ") + kAxes[channel - 6];
  else if (channel == 15)
    what = "Changes its size";
  else if (channel == 17)
    what = "Changes how solid it looks";
  const double time = NumberOf(event, "time");
  return what + (how == 1 ? " by " : how == 2 ? " times " : " to ") + Short(NumberOf(event, "v")) + (time > 0 ? " in " + Short(time) + " s" : "");
}

std::string DescribePath(const TextNode& event) {
  const auto what = static_cast<int>(NumberOf(event, "do"));
  constexpr std::pair<int, const char*> kWords[] = {{2, "Takes another path"}, {4, "Leaves its path"}, {8, "Stops on its path"}, {0x10, "Starts on its path"}, {0x20, "Stops or starts on its path"},
                                                    {0x100, "Turns back on its path"}, {0x400, "Goes on to a point of its path"}, {0x800, "Jumps to a point of its path"}};
  for (const auto& [bit, word] : kWords)
    if (what & bit)
      return word;
  return "Something with its path";
}

} // namespace

void SetSetting(TextNode& object, TextNode part) {
  TextNode* settings = object.Find("actor_variables");
  if (!settings) {
    object.parts.push_back(TextNode::Group("ACTOR_VARIABLES", {}, static_cast<std::uint8_t>(object.depth + 1)));
    settings = &object.parts.back();
  }
  part.depth = static_cast<std::uint8_t>(settings->depth + 1);
  if (TextNode* const old = settings->Find(part.name)) {
    *old = std::move(part);
    return;
  }
  auto parts = std::move(settings->parts);
  parts.push_back(std::move(part));
  SetParts(*settings, std::move(parts));
}

void SetNumber(TextNode& object, const char* name, double value) { SetSetting(object, TextNode::Floats(name, {value}, 2)); }

double Setting(const TextNode& object, const char* name, double other) {
  const TextNode* const settings = object.Find("actor_variables");
  const TextNode* const part = settings ? settings->Find(name) : nullptr;
  return part ? part->Number(other) : other;
}

void FollowPath(TextNode& object, long long path) {
  std::erase_if(object.parts, [](const TextNode& part) { return SameName(part.name, "pathid"); });
  if (path != 0)
    object.parts.push_back(TextNode::Whole("PATHID", path, static_cast<std::uint8_t>(object.depth + 1)));
}

TextNode WholePart(const char* name, long long number) { return TextNode::Whole(name, number, 0); }
TextNode WordPart(const char* name, const std::string& text) { return TextNode::Words(name, text, 0); }
TextNode NumberPart(const char* name, double number) { return TextNode::Floats(name, {number}, 0); }

TextNode CausePart(const char* kind, std::vector<TextNode> more) {
  std::vector<TextNode> parts = {WordPart("CM", ""), NumberPart("CR", 0), WholePart("CP", 0), WholePart("CC", 0)};
  std::move(more.begin(), more.end(), std::back_inserter(parts));
  return Named("CAUSE", kind, std::move(parts));
}

TextNode EventPart(const char* kind, long long target, std::vector<TextNode> more, double delay) {
  std::vector<TextNode> parts = {WholePart("TARGETID", target), WholePart("EF", 0), NumberPart("ED", delay), WholePart("EX", 0), NumberPart("EP", 0),
                                 NumberPart("ER", 0), NumberPart("EL", 0), WholePart("EE", 0), WholePart("ES", 0), WordPart("EA", "")};
  std::move(more.begin(), more.end(), std::back_inserter(parts));
  return Named("EVENT", kind, std::move(parts));
}

TextNode LinkPart(TextNode cause, std::vector<TextNode> events, const std::string& comment) {
  std::vector<TextNode> parts;
  if (!comment.empty())
    parts.push_back(WordPart("COMMENT", comment));
  parts.push_back(std::move(cause));
  parts.push_back(TextNode::Group("EVENTS", std::move(events), 0));
  return TextNode::Group("LINK", std::move(parts), 0);
}

void AddLink(TextNode& object, TextNode link) {
  SetDepth(link, object.depth + 1);
  object.parts.push_back(std::move(link));
}

void AddEvent(TextNode& link, TextNode event) {
  TextNode* const events = link.Find("events");
  if (!events)
    return;
  SetDepth(event, events->depth + 1);
  auto parts = std::move(events->parts);
  parts.push_back(std::move(event));
  SetParts(*events, std::move(parts));
}

bool IsLink(const TextNode& part) { return SameName(part.name, "link") && part.Find("cause"); }

const TextNode* CauseOf(const TextNode& link, const char* kind) {
  const TextNode* const cause = SameName(link.name, "link") ? link.Find("cause") : nullptr;
  return cause && (!*kind || SameName(cause->text, kind)) ? cause : nullptr;
}

double NumberOf(const TextNode& node, const char* name) {
  const TextNode* const part = node.Find(name);
  return part ? part->Number() : 0;
}

std::string WordsOf(const TextNode& node, const char* name) {
  const TextNode* const part = node.Find(name);
  return part && part->IsText() ? part->Text() : "";
}

const std::vector<LinkKind>& KnownCauses() {
  const auto who = [](long long kinds) { return std::vector<TextNode>{WholePart("TYPES", kinds), WordPart("S", ""), WordPart("N", "")}; };
  static const std::vector<LinkKind> kCauses = {
      {"Setup", "The level begins", "Once, for each object", {}},
      {"Entered", "Vexx comes into it", "For a trigger zone. TYPES: 8 Vexx, 64 enemies, 4096 the camera", who(kIsVexx)},
      {"Exited", "Vexx leaves it", "For a trigger zone", who(kIsVexx)},
      {"Embarked by", "Vexx steps on it", "For a platform", who(kIsVexx)},
      {"Disembarked by", "Vexx steps off it", "For a platform", who(kIsVexx)},
      {"Platform", "It is pressed down", "For a button. C: 1 down, 2 up again", {WholePart("C", 1)}},
      {"JHit", "Vexx hits it", "", {WholePart("ATTA", 0), WholePart("KIND", 0), WholePart("OVER", 0)}},
      {"Died", "It is defeated", "For an enemy", {}},
      {"Taken", "Vexx takes it", "For a pickup", {}},
      {"Counter", "Its counter reaches a number", "N: which counter, from 1. V: the number. C: 0 is, 5 at least", {WholePart("N", 1), WholePart("C", 5), WholePart("V", 1), WholePart("OC", 2), WholePart("OV", 1)}},
      {"Timer expired", "Its timer is over", "The event that starts it is \"Starts its timer\"", {}},
      {"PathArrive", "It reaches a point of its path", "NODE: from 1. 0: any, -1: the last", {WholePart("NODE", -1), WordPart("PN", "")}},
      {"Name", "Somebody sends it a word", "The event for it is \"Sends a word\"", {WordPart("NAME", "go")}},
      {"History", "A saved number changes", "ITM: which one", {WordPart("HSTF", kGameValues), WholePart("ITM", 0), WholePart("COMP", 0), NumberPart("VAL", 0), WholePart("IOS", 0)}},
  };
  return kCauses;
}

const std::vector<LinkKind>& KnownEvents() {
  const auto change = [](int channel, int how, double value, double time) {
    return std::vector<TextNode>{WholePart("APP", how), WholePart("TACH", channel), NumberPart("V", value), NumberPart("RV", 0),   NumberPart("M", 0),       NumberPart("T", 0),
                                 NumberPart("MIN", 0),  NumberPart("MAX", 0),       NumberPart("TIME", time), WholePart("C", 0), WholePart("CVM", 0)};
  };
  static const std::vector<LinkKind> kEvents = {
      {"ChCh", "Moves up", "TACH: 0, 1, 2 along x, y, z. APP: 0 to the value V, 1 by the value V. TIME: seconds", change(1, 1, 3, 1)},
      {"ChCh", "Turns", "TACH: 6, 7, 8 around x, y, z. V: degrees", change(7, 1, 90, 1)},
      {"ChCh", "Becomes invisible slowly", "TACH 17 is how solid it looks: 0 cannot be seen, 1 is solid", change(17, 0, 0, 1)},
      {"Unhide", "Appears", "What it is on needs the setting \"Hidden for\"", {}},
      {"Hide", "Disappears", "T: for so many seconds, -1 for ever", {NumberPart("T", -1), WholePart("F", 0)}},
      {"Remove", "Is removed", "", {WholePart("F", 0)}},
      {"Path", "Starts on its path", "DO: 8 stop, 16 start, 256 turn back, 1024 stop at NODE", {WholePart("DO", 0x10), WholePart("NODE", 1), WordPart("NEW", "")}},
      {"Path", "Stops on its path", "", {WholePart("DO", 8), WholePart("NODE", 1), WordPart("NEW", "")}},
      {"Turn on", "Is turned on", "For cameras, lights and pushing zones", {}},
      {"Turn off", "Is turned off", "For cameras, lights and pushing zones", {}},
      {"CounterE", "Its counter goes up", "N: which counter, from 1. A: 1 add, 0 set. V: the number", {WholePart("A", 1), WholePart("N", 1), WholePart("V", 1)}},
      {"Timer", "Starts its timer", "T: seconds", {WholePart("A", 0), NumberPart("T", 5)}},
      {"Name.", "Gets a word", "The cause for it is \"Somebody sends it a word\"", {WordPart("NAME", "go")}},
      {"Level", "Vexx goes to a level", "LN: the level. EN: the name of the start point there", {WholePart("DO", 1), WordPart("LN", ""), WordPart("EN", ""), WholePart("F", 0), WholePart("TY", 0), WholePart("SU", 0)}},
      {"Screen flash", "The picture becomes dark for a moment", "Its color is RED, GREEN and BLUE", {NumberPart("TIME", 0.1), NumberPart("RED", 0), NumberPart("GREEN", 0), NumberPart("BLUE", 0), NumberPart("ALPHA", 1), NumberPart("FADEINTIME", 0.5), NumberPart("FADEOUTTIME", 0.5), NumberPart("RADIUS", 0)}},
      {"Play sound", "Plays a sound", "SOUNDFILE: S= and its number. DV: how far it can be heard, -1 everywhere", {WholePart("A", 1), WordPart("SOUNDFILE", "S=833"), NumberPart("DV", -1)}},
  };
  return kEvents;
}

std::string DescribeCause(const TextNode& cause) {
  const auto is = [&](const char* kind) { return SameName(cause.text, kind); };
  if (is("Entered"))
    return WhoIs(cause) + " comes into it";
  if (is("Exited"))
    return WhoIs(cause) + " leaves it";
  if (is("Embarked by"))
    return WhoIs(cause) + " steps on it";
  if (is("Disembarked by"))
    return WhoIs(cause) + " steps off it";
  if (is("Collided"))
    return WhoIs(cause) + " touches it";
  if (is("Platform"))
    return NumberOf(cause, "c") == 2 ? "It comes up again" : "It is pressed down";
  if (is("Counter"))
    return "Its counter " + Short(NumberOf(cause, "n")) + " is " + Compared(static_cast<int>(NumberOf(cause, "c"))) + Short(NumberOf(cause, "v"));
  if (is("Name"))
    return "It gets the word \"" + WordsOf(cause, "name") + "\"";
  if (is("History"))
    return "Saved number " + Short(NumberOf(cause, "itm")) + " is " + Compared(static_cast<int>(NumberOf(cause, "comp"))) + Short(NumberOf(cause, "val"));
  if (is("PathArrive")) {
    const auto point = static_cast<int>(NumberOf(cause, "node"));
    return point < 0 ? "It reaches the end of its path" : point == 0 ? "It reaches any point of its path" : "It reaches point " + std::to_string(point) + " of its path";
  }
  for (const LinkKind& known : KnownCauses())
    if (is(known.kind))
      return known.label;
  return cause.text;
}

std::string DescribeEvent(const TextNode& event) {
  const auto is = [&](const char* kind) { return SameName(event.text, kind); };
  if (is("ChCh"))
    return DescribeChange(event);
  if (is("Path"))
    return DescribePath(event);
  if (is("Name.") || is("Hey"))
    return "Gets the word \"" + WordsOf(event, is("Hey") ? "m" : "name") + "\"";
  if (is("CounterE"))
    return "Counter " + Short(NumberOf(event, "n")) + (NumberOf(event, "a") == 1 ? " goes up by " : " becomes ") + Short(NumberOf(event, "v"));
  if (is("Timer"))
    return "Its timer starts: " + Short(NumberOf(event, "t")) + " s";
  if (is("Level") && static_cast<int>(NumberOf(event, "do")) & 1) {
    const std::string level = WordsOf(event, "ln");
    return "Vexx goes to " + level.substr(level.find_last_of("\\/") + 1);
  }
  if (is("Hist"))
    return "Saved number " + Short(NumberOf(event, "itm")) + (NumberOf(event, "fnc") == 1 ? " goes up by " : " becomes ") + Short(NumberOf(event, "val"));
  for (const LinkKind& known : KnownEvents())
    if (is(known.kind))
      return known.label;
  return event.text;
}

long long TargetOf(const TextNode& event, long long self) {
  if (NumberOf(event, "es") != 0)
    return 0;
  const auto id = static_cast<long long>(NumberOf(event, "targetid"));
  return id == 0 ? self : id;
}

std::string DescribeOtherTarget(const TextNode& event) {
  switch (static_cast<int>(NumberOf(event, "es"))) {
  case 1: return "who caused it";
  case 2: return "Vexx";
  case 3: return "the camera";
  case 4: return "the level";
  case 21: return "all with the name \"" + WordsOf(event, "ea") + "\"";
  default: return "another object";
  }
}

} // namespace vexxed::editor
