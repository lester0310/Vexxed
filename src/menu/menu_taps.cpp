#include "menu/menu_taps.hpp"

#include "menu/action_buttons.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

constexpr float kWidth = 640, kHeight = 480;
constexpr float kAround = 9;                        // a finger is not exact: how far beside an entry it may be
constexpr float kWordsBeside = 90, kAboveHint = 12, kAroundArrow = 40; // the words of a button are to the left or to the right of its picture

float MiddleX(const Widget::Box& box) { return box.left + box.width / 2; }
float MiddleY(const Widget::Box& box) { return box.top + box.height / 2; }

// Below 1: the place is inside of the box, or so near. 0: in its middle
float DistanceIn(const Widget::Box& box, float aroundX, float aroundY, float x, float y) {
  return std::max(std::abs(x - MiddleX(box)) / (box.width / 2 + aroundX), std::abs(y - MiddleY(box)) / (box.height / 2 + aroundY));
}

// Entries that are not in use now wait beside the screen, or are invisible.
bool IsOnScreen(const Widget& widget, const Widget::Box& box, const LevelLinks& links) {
  const LevelLinks::State& state = links.Get(widget.object);
  return state.IsActive() && state.opacity > 0 && MiddleX(box) >= 0 && MiddleX(box) <= kWidth && MiddleY(box) >= 0 && MiddleY(box) <= kHeight;
}

struct Touched {
  std::size_t entry = LevelLinks::kNone;
  std::uint32_t buttons = 0;
};

Touched Find(const Widgets& widgets, const LevelLinks& links, float x, float y) {
  Touched entry, hint;
  float nearestEntry = 1, nearestHint = 1;
  bool hasAny = false;
  const std::vector<std::size_t> hidden = showsActions ? FindNeedlessHints(widgets, links) : std::vector<std::size_t>();
  for (const Widget& widget : widgets.All()) {
    const std::uint32_t button = widget.canHaveFocus ? 0 : MenuButtonOn(widget.picture);
    if (!widget.canHaveFocus && button == 0)
      continue;
    const Widget::Box box = widgets.Place(widget, links);
    if (!IsOnScreen(widget, box, links))
      continue;
    hasAny = true;
    if (std::find(hidden.begin(), hidden.end(), widget.object) != hidden.end())
      continue;
    // The entry with the focus is often larger than the others and covers a part of them, so the nearest middle counts.
    const bool isArrow = (button & (MenuButton::kUp | MenuButton::kDown)) != 0; // small, and without words
    const float distance = button == 0 ? DistanceIn(box, kAround, kAround, x, y) : DistanceIn(box, isArrow ? kAroundArrow : kWordsBeside, kAboveHint, x, y);
    if (button == 0 && distance <= nearestEntry) {
      nearestEntry = distance;
      entry.entry = widget.object;
    } else if (button != 0 && distance <= nearestHint) {
      nearestHint = distance;
      hint.buttons = button;
    }
  }
  if (!hasAny)
    return {LevelLinks::kNone, MenuButton::kA | MenuButton::kStart | MenuButton::kAny};
  return entry.entry != LevelLinks::kNone ? entry : hint;
}

// 0: there is none. Of each heart, a red one or a black one is shown, or neither while the inventory shows another page.
int FindHeart(const Widgets& widgets, const LevelLinks& links, float x, float y) {
  int nearest = 0;
  float distance = 1;
  for (int heart = 1; heart <= links.CountShownHearts(); ++heart) {
    const auto [red, black] = links.HeartObjects(heart);
    const Widget* const widget = black == LevelLinks::kNone ? nullptr : widgets.Find(black); // the red one is no widget, but in the same place
    if (!widget || red == LevelLinks::kNone || (!links.Get(red).IsActive() && !links.Get(black).IsActive()))
      continue;
    if (const float now = DistanceIn(widgets.Place(*widget, links), 0, kAround, x, y); now <= distance) {
      distance = now;
      nearest = heart;
    }
  }
  return nearest;
}

// The volumes have a small pointer, which is a widget of its own. Nothing: there is none.
std::optional<float> FindPointer(const Widgets& widgets, const LevelLinks& links, std::size_t slider) {
  constexpr float kWidestPointer = 40;
  const Widget* const entry = widgets.Find(slider);
  if (!entry)
    return std::nullopt;
  const Widget::Box box = widgets.Place(*entry, links);
  for (const Widget& widget : widgets.All()) {
    if (widget.canHaveFocus || widget.picture.empty())
      continue;
    const Widget::Box pointer = widgets.Place(widget, links);
    if (pointer.width <= kWidestPointer && IsOnScreen(widget, pointer, links) && DistanceIn(box, 0, 0, MiddleX(pointer), MiddleY(pointer)) <= 1)
      return MiddleX(pointer);
  }
  return std::nullopt;
}

} // namespace

std::vector<std::size_t> FindNeedlessHints(const Widgets& widgets, const LevelLinks& links) {
  constexpr float kCorner = 180, kLowest = 400, kBeside = 110, kSameLine = 14; // on the PlayStation 2, "Back" is 165 from the side
  std::vector<std::size_t> out;
  for (const Widget& hint : widgets.All()) {
    const Widget::Box place = widgets.Place(hint, links);
    const float x = MiddleX(place), y = MiddleY(place);
    const bool isInCorner = y > kLowest && (x < kCorner || x > kWidth - kCorner);
    const bool isAcceptOrBack = isInCorner && (MenuButtonOn(hint.picture) & (MenuButton::kA | MenuButton::kB)) != 0;
    if (hint.canHaveFocus || (!isAcceptOrBack && hint.picture.find("osg_bf_dpad") == std::string::npos) || !IsOnScreen(hint, place, links))
      continue;
    std::vector<std::size_t> words;
    bool isMore = false; // "Listen" in the diary: this A does something that no entry does
    for (const Widget& other : widgets.All()) {
      const Widget::Box box = widgets.Place(other, links);
      if (other.canHaveFocus || !other.picture.empty() || std::abs(MiddleX(box) - x) >= kBeside || std::abs(MiddleY(box) - y) >= kSameLine || !IsOnScreen(other, box, links))
        continue;
      words.push_back(other.object);
      isMore = isMore || other.textFile.ends_with("addendum.txm");
    }
    if (isMore)
      continue;
    out.push_back(hint.object);
    out.insert(out.end(), words.begin(), words.end());
  }
  return out;
}

LevelLinks::Buttons WithoutNeedlessStart(LevelLinks::Buttons buttons, const LevelLinks& links) {
  constexpr std::uint32_t kBoth = MenuButton::kA | MenuButton::kStart;
  if ((buttons.pressed & kBoth) == kBoth && links.Focus() != LevelLinks::kNone && links.FeelsPressed(links.Focus(), MenuButton::kA)) {
    buttons.pressed &= ~MenuButton::kStart;
    buttons.held &= ~MenuButton::kStart;
  }
  return buttons;
}

LevelLinks::Buttons WithBackThatKeeps(LevelLinks::Buttons buttons, const Widgets& widgets, const LevelLinks& links) {
  constexpr std::uint32_t kSides = MenuButton::kLeft | MenuButton::kRight, kBoth = MenuButton::kB | MenuButton::kBack;
  const std::size_t entry = links.Focus();
  if (!showsActions || (buttons.pressed & MenuButton::kB) == 0 || entry == LevelLinks::kNone || !widgets.Find(entry))
    return buttons;
  // Only the volumes and the headphones change by left and right, and have an answer of their own to both A and B.
  if ((links.FeelsHeld(entry, kSides) || links.FeelsPressed(entry, kSides)) && links.FeelsPressed(entry, MenuButton::kA) && links.FeelsPressed(entry, kBoth)) {
    buttons.pressed = (buttons.pressed & ~kBoth) | MenuButton::kA;
    buttons.held = (buttons.held & ~kBoth) | MenuButton::kA;
  }
  return buttons;
}

// Left and right move the pointer for as long as they are held, but slowly. So it goes on when the finger has only tapped.
std::uint32_t MenuTaps::Slide(const Widgets& widgets, const LevelLinks& links) {
  constexpr float kNear = 6;
  constexpr int kLongest = 30; // it is at the end of the bar
  const auto pointer = m_slider != LevelLinks::kNone && links.Focus() == m_slider ? FindPointer(widgets, links, m_slider) : std::nullopt;
  if (!pointer) {
    m_slider = LevelLinks::kNone;
    return 0;
  }
  m_stuck = *pointer == m_pointer ? m_stuck + 1 : 0;
  m_pointer = *pointer;
  const float way = m_slideTo - *pointer;
  return std::abs(way) <= kNear || m_stuck > kLongest ? 0 : way < 0 ? MenuButton::kLeft : MenuButton::kRight;
}

std::uint32_t MenuTaps::Update(const MenuFinger* finger, const Widgets& widgets, LevelLinks& links, LevelLinks::Output& output) {
  if (!finger) {
    m_entry = LevelLinks::kNone;
    m_buttons = 0;
    m_heart = 0;
    const std::uint32_t slides = Slide(widgets, links);
    if (slides == 0)
      m_slider = LevelLinks::kNone;
    return slides;
  }
  if (finger->begins) {
    m_slider = LevelLinks::kNone;
    m_heart = FindHeart(widgets, links, finger->x, finger->y);
    if (m_heart != 0 && m_heart != links.ChosenHeart()) {
      links.ChooseBefore(std::exchange(m_heart, 0));
      m_entry = LevelLinks::kNone;
      m_buttons = 0;
      return MenuButton::kRight;
    }
    const Touched touched = Find(widgets, links, finger->x, finger->y);
    m_entry = touched.entry;
    m_buttons = touched.buttons;
    if (m_entry != LevelLinks::kNone && !links.GiveFocus(m_entry, output))
      m_entry = LevelLinks::kNone;
  }
  if (m_heart != 0)
    return finger->ends && std::exchange(m_heart, 0) == FindHeart(widgets, links, finger->x, finger->y) ? MenuButton::kA | MenuButton::kStart : 0;
  const std::size_t entry = m_entry;
  const std::uint32_t buttons = m_buttons;
  if (finger->ends) {
    m_entry = LevelLinks::kNone;
    m_buttons = 0;
  }
  if (entry != LevelLinks::kNone && links.Focus() == entry && links.FeelsHeld(entry, MenuButton::kLeft | MenuButton::kRight)) { // A would close the page
    if (m_slider != entry || m_slideTo != finger->x)
      m_stuck = 0;
    m_slider = entry;
    m_slideTo = finger->x;
    return Slide(widgets, links);
  }
  if (!finger->ends)
    return 0;
  // An entry may have moved below a finger that is still. One that has gone away takes the choice back.
  const Touched last = finger->IsStill() ? Touched{entry, buttons} : Find(widgets, links, finger->x, finger->y);
  if (entry != LevelLinks::kNone)
    return last.entry == entry && links.Focus() == entry ? MenuButton::kA | MenuButton::kStart : 0;
  return last.buttons == buttons ? buttons : 0;
}

} // namespace vexxed
