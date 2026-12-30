// Settings and links of objects, made and read. A link is one cause with the events that follow it, see docs/notes/links.md:
//   LINK  CAUSE + kind (its parameters), EVENTS  EVENT + kind (TARGETID: who gets it, ED: seconds of delay, and its own parameters)
#pragma once

#include "level_document.hpp"

#include <optional>
#include <string>
#include <vector>

namespace vexxed::editor {

constexpr char kGameValues[] = "$\\Data\\History\\Game.hst"; // the list of saved values that most links use

// Settings of an object. Setting one adds it if there is none.
void SetSetting(TextNode& object, TextNode part);
void SetNumber(TextNode& object, const char* name, double value);
double Setting(const TextNode& object, const char* name, double other = 0);
void FollowPath(TextNode& object, long long path); // 0: none

// Parts of a link. The numbers that they get here do not matter where the link goes: AddLink puts them right.
TextNode CausePart(const char* kind, std::vector<TextNode> more = {});
TextNode EventPart(const char* kind, long long target, std::vector<TextNode> more = {}, double delay = 0);
TextNode LinkPart(TextNode cause, std::vector<TextNode> events, const std::string& comment = {});
TextNode WholePart(const char* name, long long number); // parameters
TextNode WordPart(const char* name, const std::string& text);
TextNode NumberPart(const char* name, double number);
void AddLink(TextNode& object, TextNode link);
void AddEvent(TextNode& link, TextNode event);

// Null if the link has another cause. An empty `kind` fits all.
const TextNode* CauseOf(const TextNode& link, const char* kind = "");
bool IsLink(const TextNode& part);
double NumberOf(const TextNode& node, const char* name);
std::string WordsOf(const TextNode& node, const char* name);

// Causes and events that the editor knows by a plain name, with the parameters that a new one gets
struct LinkKind {
  const char* kind;  // as in the files
  const char* label; // for the player
  const char* help;
  std::vector<TextNode> usual;
};
const std::vector<LinkKind>& KnownCauses();
const std::vector<LinkKind>& KnownEvents();
// "Vexx enters it", or the word of the files if the editor has no name for it
std::string DescribeCause(const TextNode& cause);
std::string DescribeEvent(const TextNode& event); // without its target
// The object that gets the event: its ID, or 0 if the event says it in another way. `self`: the ID of the object with the link
long long TargetOf(const TextNode& event, long long self);
std::string DescribeOtherTarget(const TextNode& event); // for those with 0

} // namespace vexxed::editor
