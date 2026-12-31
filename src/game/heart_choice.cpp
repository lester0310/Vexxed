// The menus where the player chooses a world and a heart. See heart_choice.hpp.
//
// The menu has an object with counters: the first is the world, the third the heart, both from 0. Ten hearts "Heart1" to "Heart10"
// and ten black shapes "Black1" to "Black10" stand in a row; their links show the right ones when they hear a name.
#include "heart_choice.hpp"

#include "game/level_links.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace vexxed {

namespace hearts {
namespace {

constexpr std::array<int, kWorlds + 1> kCounts{0, 10, 9, 9, 9, 10, 9, 8, 9, 8};
constexpr int kAll = 81;
// Numbers of texts; those below 0 are in the addendum.
constexpr std::array<int, kAll + 1> kHints{
    0,   1,   4,   3,   -53, 81,  19,  21,  -54, 5,   -55, 28,  25,  -56, -57, 27,  -58, 92,  29,  -55, 13,
    -60, 31,  32,  -61, -62, -63, 17,  -55, 57,  55,  56,  68,  -64, -65, 69,  59,  -55, 88,  86,  85,  87,
    -66, 99,  117, -67, 89,  -55, 37,  40,  -68, -69, 75,  45,  38,  41,  -55, 50,  49,  -70, 109, 117, -71,
    113, -55, 121, 122, 123, -72, -73, 124, 140, 125, -55, 133, 134, 135, 136, 100, 141, 137, -55};

int Around(int value, int count) { return (value % count + count) % count; }

} // namespace

int CountIn(int world) { return world >= 1 && world <= kWorlds ? kCounts[static_cast<std::size_t>(world)] : 0; }

int NumberOf(int world, int heart) {
  int number = heart;
  for (int before = 1; before < world; ++before)
    number += CountIn(before);
  return number;
}

Hint HintFor(int number) {
  const int text = number >= 1 && number <= kAll ? kHints[static_cast<std::size_t>(number)] : 0;
  return {text < 0, text < 0 ? -text : text};
}

std::pair<int, int> GoAround(int world, int heart) {
  world = Around(world, kWorlds);
  return {world, Around(heart, CountIn(world + 1))};
}

} // namespace hearts

std::size_t LevelLinks::FindByName(const std::string& name) const {
  const auto& all = m_level.objects;
  const auto found = std::find_if(all.begin(), all.end(), [&](const LinkedLevel::Object& object) { return object.name == name; });
  return found == all.end() ? kNone : static_cast<std::size_t>(found - all.begin());
}

void LevelLinks::TellName(std::size_t object, const char* name) {
  LinkTrigger trigger;
  trigger.kind = CauseKind::Name;
  trigger.name = name;
  Handle(object, trigger);
}

// FindHeart: the finger points at the chosen heart, so that the light can move there.
bool LevelLinks::PointAtHeart(int heart) {
  const std::size_t found = FindByName("Heart" + std::to_string(heart));
  if (found != kNone)
    m_fingers[0] = found;
  return found != kNone;
}

// `source` has the counters.
void LevelLinks::ChooseHeart(int action, std::size_t source, std::size_t target) {
  enum { kShow = 0, kNextWorld = 3, kPreviousWorld = 4, kNextHeart = 7, kPreviousHeart = 8, kFirstMissing = 9 };
  auto& counters = m_objects[source].counters;
  if (counters.size() < 3)
    return;
  m_heartChooser = source;
  int &world = counters[0], &heart = counters[2];
  const int before = world + 1;
  std::tie(world, heart) = hearts::GoAround(world, heart);
  if (action == kShow)
    return ShowHearts(world + 1, heart + 1, target);

  if (action == kNextWorld || action == kPreviousWorld) { // only those that he has seen; without any, the first
    const int step = action == kNextWorld ? 1 : -1, start = world;
    int next = start;
    do
      next = hearts::GoAround(next + step, 0).first;
    while (next != start && History(hearts::kWorldsSeenFile, next + 1) == 0);
    if (History(hearts::kWorldsSeenFile, next + 1) == 0)
      next = 0;
    SetCounter(source, 2, 0);
    SetCounter(source, 0, next);
    return TellName(source, "ZoneChanged");
  }

  if (action == kFirstMissing) {
    for (int one = 1; one <= hearts::CountIn(before); ++one)
      if (History(hearts::kFile, hearts::NumberOf(before, one)) == 0) {
        heart = one - 1;
        break;
      }
  } else {
    heart = hearts::GoAround(world, heart + (action == kNextHeart ? 1 : -1)).second;
  }
  if (PointAtHeart(heart + 1))
    TellName(source, "HeartChosen");
}

int LevelLinks::CountShownHearts() const {
  return m_heartChooser == kNone ? 0 : hearts::CountIn(hearts::GoAround(m_objects[m_heartChooser].counters[0], 0).first + 1);
}
int LevelLinks::ChosenHeart() const { return m_heartChooser == kNone ? 0 : m_objects[m_heartChooser].counters[2] + 1; }
std::array<std::size_t, 2> LevelLinks::HeartObjects(int heart) const {
  return {FindByName("Heart" + std::to_string(heart)), FindByName("Black" + std::to_string(heart))};
}
void LevelLinks::ChooseBefore(int heart) {
  if (m_heartChooser != kNone)
    m_objects[m_heartChooser].counters[2] = heart - 2; // GoAround makes the last one of -1
}

// DeterminePauseMenuHintText: the text about the heart, and the row of all hearts of its world
void LevelLinks::ShowHearts(int world, int heart, std::size_t text) {
  const auto write = [&](std::size_t widget, const char* file, int number) {
    LinkEvent event;
    event.kind = EventKind::Widget;
    event.parameters.values.push_back({"w_tmf", file, 0});
    event.parameters.values.push_back({"w_tmn", "", static_cast<double>(number)});
    m_output->ChangeWidget(widget, event);
  };
  const hearts::Hint hint = hearts::HintFor(hearts::NumberOf(world, heart));
  write(text, hint.isInAddendum ? "$\\Data\\Text\\ADDENDUM.txm" : "$\\Data\\Text\\HeartHints.txm", hint.number);
  constexpr int kFirstWorldName = 25; // in this file
  if (const std::size_t title = m_objects[text].finger; title != kNone)
    write(title, "$\\Data\\Text\\Zones.txm", kFirstWorldName + world - 1);

  // They stand in the middle between the places of the first and the last one.
  const std::size_t first = FindByName("Heart1"), last = FindByName("Heart10");
  const int count = hearts::CountIn(world);
  float step = 1, x = 0;
  if (first != kNone && last != kNone) {
    const float width = m_level.objects[last].position[0] - m_level.objects[first].position[0];
    step = width / (hearts::kMostInWorld - 1);
    x = m_level.objects[first].position[0] + (width - step * static_cast<float>(count - 1)) / 2;
  }
  for (int one = 1; one <= hearts::kMostInWorld; ++one, x += step) {
    const std::size_t red = FindByName("Heart" + std::to_string(one)), black = FindByName("Black" + std::to_string(one));
    if (red == kNone || black == kNone)
      continue;
    for (const std::size_t object : {red, black}) {
      m_objects[object].state.position[0] = x;
      SetPlace(object);
    }
    TellName(red, one > count ? "does not exist" : History(hearts::kFile, hearts::NumberOf(world, one)) != 0 ? "show as picked up" : "show as not picked up");
  }
  PointAtHeart(heart);
}

// CLinkEventToFinger. Objects of other levels cannot be meant: only one level is there at a time.
void LevelLinks::PointFinger(std::size_t source, std::size_t target, const LinkParameters& parameters) {
  constexpr std::uint32_t kBackwards = 1;
  if (!parameters.Text("n").empty() || !parameters.Text("l").empty())
    return;
  const int which = parameters.Integer("k");
  if (which == 0 && source != kNone)
    (parameters.Bits("f") & kBackwards) != 0 ? m_objects[target].finger = source : m_objects[source].finger = target;
  else if (which >= 1 && static_cast<std::size_t>(which) <= m_fingers.size())
    m_fingers[static_cast<std::size_t>(which - 1)] = target;
}

} // namespace vexxed
