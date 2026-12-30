#include "puzzles.hpp"

#include "kinds.hpp"
#include "link_parts.hpp"
#include "path_edit.hpp"

#include "files/links.hpp" // SameName

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr char kButtonBase[] = "data\\actors\\platforms\\templates\\genericbutton\\buttonbase\\buttonbase.atr",
               kButtonTop[] = "data\\actors\\platforms\\templates\\genericbutton\\buttontop\\buttontop.atr";
constexpr int kVexxComes = 8;

TextNode Change(long long target, int channel, float by, float seconds, float delay) {
  return EventPart("ChCh", target, {WholePart("APP", 1), WholePart("TACH", channel), NumberPart("V", by), NumberPart("TIME", seconds), WholePart("C", 0)}, delay);
}

// What happens to one object. `isBack`: the opposite, later
void AddEvents(const Puzzle& puzzle, long long target, bool isBack, std::vector<TextNode>& out) {
  const float delay = isBack ? puzzle.back : 0;
  switch (puzzle.then) {
  case Then::Open:
    for (int axis = 0; axis < 3; ++axis)
      if (const float way = puzzle.move[static_cast<std::size_t>(axis)]; way != 0)
        out.push_back(Change(target, axis, isBack ? -way : way, puzzle.seconds, delay));
    break;
  case Then::Appear:
  case Then::Disappear:
    if ((puzzle.then == Then::Appear) != isBack)
      out.push_back(EventPart("Unhide", target, {}, delay));
    else
      out.push_back(EventPart("Hide", target, {NumberPart("T", -1), WholePart("F", 0)}, delay));
    break;
  case Then::Go: out.push_back(EventPart("Path", target, {WholePart("DO", isBack ? 8 : 0x10), WholePart("NODE", 1), WordPart("NEW", "")}, delay)); break;
  }
}

TextNode Sound(long long at) { return EventPart("Play sound", at, {WholePart("A", 1), WordPart("SOUNDFILE", "S=833"), NumberPart("DV", -1)}); }

// Links without a way back happen only once.
TextNode Once(TextNode cause, const Puzzle& puzzle) {
  if (TextNode* const rest = cause.Find("cr"))
    rest->SetNumbers({puzzle.back > 0 ? puzzle.back + (puzzle.then == Then::Open ? puzzle.seconds : 0) : -1.0});
  return cause;
}

Key AddButton(LevelDocument& document, const Vector& ground, const HeightOf& height, std::vector<Key>& made, unsigned gesture) {
  constexpr float kAbove = 0.0477f; // of the top above the base, in the levels of the game
  const Vector place = ground + Vector{0, height(kButtonBase), 0};
  TextNode base = NewObject(kButtonBase, "Button base", place);
  SetSetting(base, TextNode::Whole("TYPE", 1, 2));
  SetSetting(base, TextNode::Whole("COLLIDES", 3, 2));
  SetSetting(base, TextNode::Whole("TOUCHES", 1024, 2));
  TextNode top = NewObject(kButtonTop, "Button", place + Vector{0, kAbove, 0});
  SetSetting(top, TextNode::Whole("TOUCHES", 1024, 2));
  const Key key = document.Add(std::move(top), "Make a puzzle", gesture);
  made.push_back(key);
  made.push_back(document.Add(std::move(base), "Make a puzzle", gesture));
  return key;
}

void AddTo(LevelDocument& document, Key key, TextNode link, unsigned gesture) {
  document.Change({key}, [&](TextNode& node) { AddLink(node, link); }, "Make a puzzle", gesture);
}

// Each of them counts up on a helper, whose own link has the results.
void Count(LevelDocument& document, const Puzzle& puzzle, const char* cause, const Vector& ground, std::vector<TextNode> events, std::vector<Key>& made, unsigned gesture) {
  const int all = static_cast<int>(puzzle.causes.size()), wanted = puzzle.count > 0 ? std::min(puzzle.count, all) : all;
  TextNode helper = NewObject(kHelper, puzzle.when == When::Defeated ? "Counts the defeated" : "Counts the collected", ground + Vector{0, 1, 0});
  SetSetting(helper, TextNode::Whole("COUNTERS", 1, 2));
  SetNumber(helper, "AU_D", -1);
  AddLink(helper, LinkPart(Once(CausePart("Counter", {WholePart("N", 1), WholePart("C", 5), WholePart("V", wanted), WholePart("OC", 2), WholePart("OV", wanted)}), puzzle), std::move(events)));
  const Key counter = document.Add(std::move(helper), "Make a puzzle", gesture);
  made.push_back(counter);
  const long long id = IdOf(*document.Find(counter));
  for (const Key key : puzzle.causes)
    AddTo(document, key, LinkPart(CausePart(cause), {EventPart("CounterE", id, {WholePart("A", 1), WholePart("N", 1), WholePart("V", 1)})}), gesture);
}

std::string FindMistake(const LevelDocument& document, const Puzzle& puzzle) {
  if (puzzle.results.empty())
    return "Choose what should " + std::string(puzzle.then == Then::Open ? "open" : puzzle.then == Then::Go ? "start on its path" : puzzle.then == Then::Appear ? "appear" : "disappear");
  for (const std::vector<Key>* const keys : {&puzzle.causes, &puzzle.results})
    for (const Key key : *keys)
      if (const NodePtr node = document.Find(key); !node || !IsObject(*node))
        return "One of the chosen objects is gone";
  const auto kindOf = [&](Key key) { return KindOf(TypeOf(*document.Find(key))); };
  if (puzzle.when == When::Defeated && (puzzle.causes.empty() || !std::all_of(puzzle.causes.begin(), puzzle.causes.end(), [&](Key key) { return kindOf(key) == Kind::Enemy; })))
    return "Choose the enemies that Vexx must defeat";
  if (puzzle.when == When::Collected && (puzzle.causes.empty() || !std::all_of(puzzle.causes.begin(), puzzle.causes.end(), [&](Key key) { return kindOf(key) == Kind::Pickup; })))
    return "Choose the pickups that Vexx must collect";
  if (puzzle.then == Then::Go && !std::all_of(puzzle.results.begin(), puzzle.results.end(), [&](Key key) { return PathOf(document, key).has_value(); }))
    return "What should start needs a path first";
  if (puzzle.then == Then::Open && Length(puzzle.move) == 0)
    return "It would open by 0 meters";
  return {};
}

} // namespace

const ChoiceInfo& InfoOf(When when) {
  static constexpr ChoiceInfo kInfos[kWhens] = {
      {"Vexx jumps on a button", "A new button, or one that you choose. As in the game, it only goes down when he jumps on it"},
      {"Vexx comes into a zone", "A new zone, or one that you choose"},
      {"Enemies are defeated", "Those that you choose"},
      {"Things are collected", "Pickups that you choose"},
  };
  return kInfos[static_cast<std::size_t>(when)];
}

const ChoiceInfo& InfoOf(Then then) {
  static constexpr ChoiceInfo kInfos[kThens] = {
      {"Something opens", "It moves away, such as a door"},
      {"Something appears", "A heart, a platform, an enemy: until then it is hidden"},
      {"Something disappears", "Such as a wall"},
      {"Something starts on its path", "Until then it waits"},
  };
  return kInfos[static_cast<std::size_t>(then)];
}

std::vector<TextNode> PrepareResults(LevelDocument& document, const Puzzle& puzzle, unsigned gesture) {
  std::vector<TextNode> events;
  for (const bool isBack : {false, true})
    for (const Key key : puzzle.results)
      if (!isBack || puzzle.back > 0)
        AddEvents(puzzle, IdOf(*document.Find(key)), isBack, events);
  document.Change(puzzle.results, [&](TextNode& node) {
    if (puzzle.then == Then::Appear)
      SetNumber(node, "HIDE", -1);
    if (puzzle.then == Then::Go)
      SetWaitsForLink(node, true);
  }, "Make a puzzle", gesture);
  return events;
}

std::optional<std::vector<Key>> MakePuzzle(LevelDocument& document, const Puzzle& puzzle, const Vector& ground, const HeightOf& height, std::string& error, unsigned gesture) {
  error = FindMistake(document, puzzle);
  if (!error.empty())
    return std::nullopt;
  std::vector<TextNode> events = PrepareResults(document, puzzle, gesture);
  std::vector<Key> made;
  const auto came = [] { return CausePart("Entered", {WholePart("TYPES", kVexxComes), WordPart("S", ""), WordPart("N", "")}); };
  const auto pressed = [] { return CausePart("Platform", {WholePart("C", 1)}); };
  switch (puzzle.when) {
  case When::Button:
  case When::Zone: {
    const bool isButton = puzzle.when == When::Button;
    std::vector<Key> causes = puzzle.causes;
    if (causes.empty() && isButton)
      causes.push_back(AddButton(document, ground, height, made, gesture));
    if (causes.empty()) {
      made = AddZone(document, {Zone::Trigger, ground, {4, 3, 4}}, gesture);
      causes.push_back(made.front());
    }
    for (const Key key : causes) {
      std::vector<TextNode> all = events;
      if (isButton)
        all.push_back(Sound(IdOf(*document.Find(key))));
      AddTo(document, key, LinkPart(Once(isButton ? pressed() : came(), puzzle), std::move(all)), gesture);
    }
    break;
  }
  case When::Defeated: Count(document, puzzle, "Died", ground, std::move(events), made, gesture); break;
  case When::Collected: Count(document, puzzle, "Taken", ground, std::move(events), made, gesture); break;
  }
  return made.empty() ? puzzle.causes : made;
}

} // namespace vexxed::editor
