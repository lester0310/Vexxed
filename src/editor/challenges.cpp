#include "challenges.hpp"

#include "kinds.hpp"
#include "link_parts.hpp"
#include "own_models.hpp"

#include "files/links.hpp" // SameName

#include <algorithm>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr int kVexxComes = 8;
constexpr char kCheckpoint[] = "vexxed_checkpoint", kNewCheckpoint[] = "checkpoint"; // the event of the port, and the word that the zone gets for it
constexpr int kDone = 833, kRing = 833;                                              // sounds

TextNode Came() { return CausePart("Entered", {WholePart("TYPES", kVexxComes), WordPart("S", ""), WordPart("N", "")}); }

TextNode Shows(const std::string& text, float seconds) {
  constexpr int kWhite = 0xFFFFFF;
  return EventPart("jmsg", 0, {NumberPart("T", seconds), WordPart("VM_T", text), WholePart("VM_FC", kWhite), WholePart("VM_B", 0), WholePart("DCTL", 0), WholePart("FAST", 0),
                               WholePart("INTR", 1), WholePart("AUTP", 0)});
}

TextNode Sound(long long at, int number) {
  return EventPart("Play sound", at, {WholePart("A", 1), WordPart("SOUNDFILE", "S=" + std::to_string(number)), NumberPart("DV", -1)});
}

TextNode Hides(long long target) { return EventPart("Hide", target, {NumberPart("T", -1), WholePart("F", 0)}); }
TextNode Counts(long long target, int counter, bool adds, int value) {
  return EventPart("CounterE", target, {WholePart("A", adds ? 1 : 0), WholePart("N", counter), WholePart("V", value)});
}
TextNode Reaches(int counter, int value) { // for the first time
  return CausePart("Counter", {WholePart("N", counter), WholePart("C", 5), WholePart("V", value), WholePart("OC", 2), WholePart("OV", value)});
}

void SetPause(TextNode& cause, double seconds) { // below 0: only once
  if (TextNode* const pause = cause.Find("cr"))
    pause->SetNumbers({seconds});
}

const TextNode* FindMessage(const TextNode& link) {
  const TextNode* const events = CauseOf(link, "Entered") ? link.Find("events") : nullptr;
  return events && events->parts.size() == 1 && SameName(events->parts[0].text, "jmsg") ? &events->parts[0] : nullptr;
}

bool AreAll(const LevelDocument& document, const std::vector<Key>& keys, Kind kind) {
  return std::all_of(keys.begin(), keys.end(), [&](Key key) {
    const NodePtr node = document.Find(key);
    return node && IsObject(*node) && KindOf(TypeOf(*node)) == kind;
  });
}

std::string RingType(LevelDocument& document, unsigned gesture) {
  for (const OwnEntry& one : OwnModelsOf(document))
    if (one.model.file.empty() && one.model.block == Block::Ring)
      return one.model.type;
  OwnModel ring;
  ring.name = InfoOf(Block::Ring).name;
  ring.type = NewOwnType(ring.name);
  ring.block = Block::Ring;
  ring.isSolid = false;
  ring.color = {0.85f, 0.55f, 0.08f};
  AddOwnModel(document, ring, gesture);
  return ring.type;
}

} // namespace

void SetMessage(TextNode& object, const Message& message) {
  const auto old = std::find_if(object.parts.begin(), object.parts.end(), [](const TextNode& part) { return FindMessage(part) != nullptr; });
  if (old != object.parts.end())
    object.parts.erase(old);
  constexpr double kNotAtOnce = 1; // more than the time that it is shown, so that it does not come twice
  TextNode cause = Came();
  SetPause(cause, message.isOnce ? -1 : message.seconds + kNotAtOnce);
  AddLink(object, LinkPart(std::move(cause), {Shows(message.text, message.seconds)}));
}

std::optional<Message> MessageOf(const TextNode& object) {
  for (const TextNode& part : object.parts)
    if (const TextNode* const event = FindMessage(part))
      return Message{WordsOf(*event, "vm_t"), static_cast<float>(NumberOf(*event, "t")), NumberOf(*CauseOf(part), "cr") < 0};
  return std::nullopt;
}

Key AddMessage(LevelDocument& document, const Message& message, const Vector& ground, unsigned gesture) {
  const Key key = AddZone(document, {Zone::Trigger, ground, {4, 3, 4}}, gesture).front();
  document.Change({key}, [&](TextNode& node) {
    if (TextNode* const name = node.Find("NAME"))
      *name = TextNode::Words("NAME", "Message", name->depth);
    SetMessage(node, message);
  }, "Add a message", gesture);
  return key;
}

bool IsCheckpoint(const TextNode& object) {
  return std::any_of(object.parts.begin(), object.parts.end(), [](const TextNode& part) {
    const TextNode* const events = IsLink(part) ? part.Find("events") : nullptr;
    return events && std::any_of(events->parts.begin(), events->parts.end(), [](const TextNode& event) { return SameName(event.text, kCheckpoint); });
  });
}

Key AddCheckpoint(LevelDocument& document, const Vector& ground, float degrees, unsigned gesture) {
  const Key key = AddZone(document, {Zone::Trigger, ground, {5, 4, 5}}, gesture).front();
  const long long id = IdOf(*document.Find(key));
  document.Change({key}, [&](TextNode& node) {
    if (TextNode* const name = node.Find("NAME"))
      *name = TextNode::Words("NAME", "Checkpoint", name->depth);
    SetVector(node, "ROT", {0, degrees, 0});
    AddLink(node, LinkPart(Came(), {EventPart(kCheckpoint, id)}));
    AddLink(node, LinkPart(CausePart("Name", {WordPart("NAME", kNewCheckpoint)}), {Shows("Checkpoint", 2), Sound(id, kDone)}));
  }, "Add a checkpoint", gesture);
  return key;
}

std::optional<std::vector<Key>> MakeWaves(LevelDocument& document, const Waves& waves, const Vector& ground, const HeightOf& height, std::string& error, unsigned gesture) {
  std::vector<Key> made;
  if (waves.waves.empty()) {
    error = "Choose the enemies of the first wave";
    return std::nullopt;
  }
  std::vector<Key> all;
  for (const auto& wave : waves.waves) {
    if (wave.empty() || !AreAll(document, wave, Kind::Enemy)) {
      error = "A wave can only have enemies, and at least one";
      return std::nullopt;
    }
    for (const Key key : wave) {
      if (std::find(all.begin(), all.end(), key) != all.end()) {
        error = "An enemy is in two waves";
        return std::nullopt;
      }
      all.push_back(key);
    }
  }
  if (waves.waves.size() == 1 && !waves.startsInZone && waves.results.empty()) {
    error = "Nothing would happen: add a second wave, or something for the end";
    return std::nullopt;
  }
  const auto step = [&](When when, const std::vector<Key>& causes, Then then, const std::vector<Key>& results) {
    Puzzle one;
    one.when = when;
    one.causes = causes;
    one.then = then;
    one.results = results;
    const auto keys = MakePuzzle(document, one, ground, height, error, gesture);
    if (keys)
      made.insert(made.end(), keys->begin(), keys->end());
    return keys.has_value();
  };
  // The end first: only it can fail, and then nothing has been changed.
  if (!waves.results.empty() && !step(When::Defeated, waves.waves.back(), waves.then, waves.results))
    return std::nullopt;
  // Those that come back after some time would make a wave without end.
  document.Change(all, [](TextNode& node) { SetSetting(node, TextNode::Whole("CREIC", 0, 2)); }, "Make waves", gesture);
  if (waves.startsInZone && !step(When::Zone, {}, Then::Appear, waves.waves.front()))
    return std::nullopt;
  for (std::size_t i = 1; i < waves.waves.size(); ++i)
    if (!step(When::Defeated, waves.waves[i - 1], Then::Appear, waves.waves[i]))
      return std::nullopt;
  return made;
}

std::optional<std::vector<Key>> MakeRace(LevelDocument& document, const Race& race, const Vector& ground, std::string& error, unsigned gesture) {
  const char* const label = "Make a race";
  const bool hasRings = race.pickups.empty();
  if ((hasRings && race.rings < 1) || !AreAll(document, race.pickups, Kind::Pickup)) {
    error = "Choose the pickups that Vexx must take in time, or at least one ring";
    return std::nullopt;
  }
  if (!std::all_of(race.results.begin(), race.results.end(), [&](Key key) { return document.Find(key) && IsObject(*document.Find(key)); })) {
    error = "One of the chosen objects is gone";
    return std::nullopt;
  }
  const Key start = AddZone(document, {Zone::Trigger, ground, {4, 3, 4}}, gesture).front();
  std::vector<Key> made{start}, goals = race.pickups;
  if (hasRings) {
    constexpr float kApart = 8, kAbove = 1.6f;
    const std::string type = RingType(document, gesture);
    const Vector way = Direction({race.way[0], 0, race.way[2]}, {0, 0, -1});
    for (int i = 1; i <= race.rings; ++i) {
      TextNode ring = NewObject(type, "Ring " + std::to_string(i), ground + way * (kApart * static_cast<float>(i)) + Vector{0, kAbove, 0});
      SetVector(ring, "SCALE", InfoOf(Block::Ring).usual);
      SetVector(ring, "ROT", {0, std::atan2(way[0], way[2]) * 57.29578f, 0});
      goals.push_back(document.Add(std::move(ring), label, gesture));
      made.push_back(goals.back());
    }
  }

  TextNode helper = NewObject(kHelper, "Race", ground + Vector{0, 1, 0});
  SetSetting(helper, TextNode::Whole("COUNTERS", 2, 2)); // 1: how many he has. 2: whether the time runs
  SetNumber(helper, "AU_D", -1);
  const Key clock = document.Add(std::move(helper), label, gesture);
  made.push_back(clock);
  const long long clockId = IdOf(*document.Find(clock)), startId = IdOf(*document.Find(start));
  const std::string name = "race" + std::to_string(clockId); // of the time, so that two races do not mix

  std::vector<TextNode> begins, ends = PrepareResults(document, {.then = race.then, .results = race.results}, gesture), fails;
  constexpr int kMinutes = 3; // "1:05"
  begins.push_back(EventPart("jcntdwn.", 0, {WholePart("A", 1), WordPart("N", name), NumberPart("T", race.seconds), WholePart("F", kMinutes), WholePart("D", 1), WholePart("DP", 0), WholePart("K", 0)}));
  begins.push_back(Hides(startId));
  begins.push_back(Sound(clockId, kDone));
  ends.push_back(EventPart("jcntdwn.", 0, {WholePart("A", 8), WordPart("N", name)}));
  ends.push_back(Shows("Done!", 3));
  ends.push_back(Sound(clockId, kDone));
  fails.push_back(Shows("The time is over", 3));
  fails.push_back(Counts(clockId, 2, false, 0));
  if (hasRings)
    fails.push_back(Counts(clockId, 1, false, 0));
  for (const Key key : goals) {
    const long long id = IdOf(*document.Find(key));
    begins.push_back(EventPart("Unhide", id));
    fails.push_back(Hides(id));
    document.Change({key}, [&](TextNode& node) {
      SetNumber(node, "HIDE", -1);
      if (hasRings)
        AddLink(node, LinkPart(Came(), {Counts(clockId, 1, true, 1), Sound(clockId, kRing), Hides(id)}));
      else
        AddLink(node, LinkPart(CausePart("Taken"), {Counts(clockId, 1, true, 1)}));
    }, label, gesture);
  }
  fails.push_back(EventPart("Unhide", startId, {}, 1));
  const auto count = static_cast<int>(goals.size());
  document.Change({clock}, [&](TextNode& node) {
    AddLink(node, LinkPart(Reaches(2, 1), begins));
    AddLink(node, LinkPart(Reaches(1, count), ends));
    AddLink(node, LinkPart(CausePart("Jcntdwn", {WordPart("N", name)}), fails));
  }, label, gesture);
  document.Change({start}, [&](TextNode& node) {
    if (TextNode* const title = node.Find("NAME"))
      *title = TextNode::Words("NAME", "Start of the race", title->depth);
    AddLink(node, LinkPart(Came(), {Counts(clockId, 2, false, 1)}));
  }, label, gesture);
  return made;
}

} // namespace vexxed::editor
