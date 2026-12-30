#include "menu/page_taps.hpp"

#include "video/flying_camera.hpp"

#include <algorithm>
#include <cmath>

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

PageTaps::Wish PageTaps::Update(const MenuFinger* finger, const PageLayout& page) {
  if (!finger) {
    m_isDrag = false;
    return {};
  }
  if (finger->begins) {
    m_isDrag = false;
    m_startFocus = page.focus;
  }
  if (page.anywhere != 0 || page.isAsking || page.rows.empty())
    return finger->ends && !m_isDrag ? Tap(*finger, page) : Wish{};

  Wish wish;
  m_isDrag = m_isDrag || !finger->IsStill();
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
  const PageLayout::Row* const row = FindRow(page, finger.x, finger.y);
  if (!row)
    return wish;
  using Way = PageLayout::Row::Tap;
  if (row->number != page.focus) {
    wish.focus = row->number;
    const bool isOnValue = finger.x >= row->value && row->bottom - row->top >= kLargeRow;
    if (row->tap == Way::AtOnce || (row->tap == Way::Value && isOnValue))
      wish.buttons = kAccept;
  } else if (row->less != 0 && std::abs(finger.x - row->less) <= kArrowReach) {
    wish.buttons = MenuButton::kLeft;
  } else if (row->more != 0 && std::abs(finger.x - row->more) <= kArrowReach) {
    wish.buttons = MenuButton::kRight;
  } else {
    wish.buttons = kAccept;
  }
  return wish;
}

} // namespace vexxed
