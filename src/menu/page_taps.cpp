#include "menu/page_taps.hpp"

#include "video/flying_camera.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

constexpr float kLargeRow = 24;     // a finger hits it without a try
constexpr float kArrowReach = 26;   // to each side of an arrow
constexpr std::uint32_t kAccept = MenuButton::kA | MenuButton::kStart;

bool IsIn(const PageLayout::Part& part, const MenuFinger& finger) {
  return finger.x >= part.left && finger.x <= part.right && finger.y >= part.top && finger.y <= part.bottom;
}

// On its value, the chosen row is as high as a large one, so that a small one is easy to change.
const PageLayout::Row* FindRow(const PageLayout& page, float x, float y) {
  for (const PageLayout::Row& row : page.rows)
    if (row.number == page.focus && x >= row.value && std::abs(y - (row.top + row.bottom) / 2) <= std::max(row.bottom - row.top, kLargeRow) / 2)
      return &row;
  for (const PageLayout::Row& row : page.rows)
    if (y >= row.top && y < row.bottom)
      return &row;
  return nullptr;
}

} // namespace

// The finger moves the list, which runs on afterwards and slows down. A row that the buttons choose comes into view.
void PageTaps::MoveList(const MenuFinger* finger, const PageLayout& page, float seconds) {
  constexpr float kSlower = 3.5f, kStops = 12, kNewest = 0.35f; // per second; units in a second; how much the last frame says about the speed
  const float view = page.viewBottom - page.viewTop, most = std::max(page.height - view, 0.0f);
  if (finger && m_isOnList && m_isDrag) {
    const float moved = m_lastY - finger->y;
    m_scroll += moved;
    if (seconds > 0)
      m_speed += (moved / seconds - m_speed) * kNewest;
  } else if (!finger) {
    m_scroll += m_speed * seconds;
    m_speed *= std::exp(-kSlower * seconds);
  }
  if (finger)
    m_lastY = finger->y;
  if (page.focus != std::exchange(m_lastFocus, page.focus)) {
    const float top = static_cast<float>(page.focus) * page.step;
    m_scroll = std::clamp(m_scroll, top + page.step - view, top);
    m_speed = 0;
  }
  const float wanted = m_scroll;
  m_scroll = std::clamp(m_scroll, 0.0f, most);
  if (wanted != m_scroll || std::abs(m_speed) < kStops)
    m_speed = 0;
}

PageTaps::Wish PageTaps::Update(const MenuFinger* finger, const PageLayout& page, float seconds) {
  const bool scrolls = page.height > 0;
  if (!finger) {
    if (scrolls)
      MoveList(nullptr, page, seconds);
    m_isDrag = false;
    return {};
  }
  if (finger->begins) {
    m_isOnList = scrolls && finger->startY >= page.viewTop && finger->startY < page.viewBottom;
    m_isDrag = m_isOnList && m_speed != 0; // it only stops the list
    m_speed = 0;
    m_lastY = finger->y;
    m_startFocus = page.focus;
  }
  if (page.anywhere != 0 || page.isAsking || page.rows.empty())
    return finger->ends && !m_isDrag ? Tap(*finger, page) : Wish{};

  Wish wish;
  if (!m_isDrag && !finger->IsStill()) {
    m_isDrag = true;
    m_lastY = finger->y;
  }
  if (scrolls) {
    MoveList(finger, page, seconds);
    return finger->ends && !m_isDrag ? Tap(*finger, page) : wish;
  }
  if (!m_isDrag)
    return finger->ends ? Tap(*finger, page) : wish;
  std::size_t focus = page.focus;
  if (page.count > page.rows.size()) { // the list goes with the finger
    const PageLayout::Row& row = page.rows.front();
    const float steps = std::round((finger->startY - finger->y) / (row.bottom - row.top));
    focus = static_cast<std::size_t>(std::clamp(static_cast<float>(m_startFocus) + steps, 0.0f, static_cast<float>(page.count - 1)));
  } else { // it stands still, and the choice goes with the finger
    const float y = std::clamp(finger->y, page.rows.front().top, page.rows.back().bottom - 1);
    for (const PageLayout::Row& row : page.rows)
      if (y >= row.top && y < row.bottom)
        focus = row.number;
  }
  if (focus != page.focus)
    wish.focus = focus;
  return wish;
}

PageTaps::Wish PageTaps::Tap(const MenuFinger& finger, const PageLayout& page) const {
  Wish wish;
  if (page.anywhere != 0) {
    wish.buttons = page.anywhere;
    return wish;
  }
  for (const PageLayout::Part& hint : page.hints)
    if (IsIn(hint, finger)) {
      wish.buttons = hint.buttons;
      return wish;
    }
  if (page.isAsking)
    return wish;
  for (std::size_t i = 0; i < page.tabs.size(); ++i)
    if (IsIn(page.tabs[i], finger)) {
      wish.tab = i;
      return wish;
    }
  if (page.right > page.left && (finger.x < page.left || finger.x > page.right)) {
    wish.buttons = MenuButton::kB;
    return wish;
  }
  if (page.height > 0 && (finger.y < page.viewTop || finger.y >= page.viewBottom))
    return wish;
  const PageLayout::Row* const row = FindRow(page, finger.x, finger.y);
  if (!row)
    return wish;
  const float reach = std::max(kArrowReach, (row->bottom - row->top) * 0.8f);
  const std::uint32_t arrow = row->less != 0 && std::abs(finger.x - row->less) <= reach   ? MenuButton::kLeft
                              : row->more != 0 && std::abs(finger.x - row->more) <= reach ? MenuButton::kRight : 0;
  using Way = PageLayout::Row::Tap;
  if (row->number != page.focus) {
    wish.focus = row->number;
    const bool isOnValue = finger.x >= row->value && row->bottom - row->top >= kLargeRow;
    if (arrow != 0)
      wish.buttons = arrow;
    else if (row->tap == Way::AtOnce || (row->tap == Way::Value && isOnValue))
      wish.buttons = kAccept;
  } else {
    wish.buttons = arrow != 0 ? arrow : kAccept;
  }
  return wish;
}

} // namespace vexxed
