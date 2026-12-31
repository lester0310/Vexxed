// Tests of fingers on the pages with the settings.
#include "menu/page_taps.hpp"
#include "video/flying_camera.hpp"

#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr std::uint32_t kAccept = MenuButton::kA | MenuButton::kStart;
using Way = PageLayout::Row::Tap;

static PageLayout Page(float step, std::size_t focus = 0, std::size_t count = 5) { // five rows from 100 on
  PageLayout page;
  for (std::size_t i = 0; i < 5; ++i) {
    const float top = 100 + static_cast<float>(i) * step;
    const float less = i == focus ? 360.0f : 0.0f, more = i == focus ? 540.0f : 0.0f;
    page.rows.push_back({i, top, top + step, 340, less, more, i == 4 ? Way::Careful : i == 3 ? Way::AtOnce : Way::Value});
  }
  page.tabs = {{100, 40, 200, 75}, {200, 40, 300, 75}};
  page.hints = {{60, 450, 150, 480, MenuButton::kB}};
  page.focus = focus;
  page.count = count;
  return page;
}
static PageTaps::Wish Tap(const PageLayout& page, float x, float y) {
  PageTaps taps;
  const MenuFinger down{x, y, x, y, true, false}, up{x, y, x + 2, y + 2, false, true};
  const PageTaps::Wish first = taps.Update(&down, page);
  CHECK(!first.focus && !first.tab && first.buttons == 0);
  return taps.Update(&up, page);
}

static void TestLarge() {
  const PageLayout page = Page(40);
  CHECK(Tap(page, 100, 150).focus == 1u && Tap(page, 100, 150).buttons == 0); // its name
  CHECK(Tap(page, 450, 150).focus == 1u && Tap(page, 450, 150).buttons == kAccept); // its value
  CHECK(!Tap(page, 100, 110).focus && Tap(page, 100, 110).buttons == kAccept); // it is chosen already
  CHECK(Tap(page, 365, 110).buttons == MenuButton::kLeft && Tap(page, 530, 110).buttons == MenuButton::kRight);
  CHECK(Tap(page, 100, 230).focus == 3u && Tap(page, 100, 230).buttons == kAccept);
  CHECK(Tap(page, 450, 270).focus == 4u && Tap(page, 450, 270).buttons == 0);
  CHECK(Tap(page, 250, 60).tab == 1u && Tap(page, 100, 460).buttons == MenuButton::kB);
  CHECK(!Tap(page, 100, 400).focus && Tap(page, 100, 400).buttons == 0); // below the rows
}

static void TestBeside() {
  PageLayout page = Page(40);
  CHECK(Tap(page, 20, 150).focus == 1u); // without edges, a row has no end
  page.left = 60, page.right = 580;
  CHECK(Tap(page, 20, 150).buttons == MenuButton::kB && !Tap(page, 20, 150).focus && Tap(page, 700, 20).buttons == MenuButton::kB);
  CHECK(Tap(page, 100, 150).focus == 1u && Tap(page, 250, 60).tab == 1u);
  page.isAsking = true;
  CHECK(Tap(page, 20, 150).buttons == 0); // a question wants an answer
}

static void TestSmall() {
  const PageLayout page = Page(15, 1);
  CHECK(Tap(page, 450, 138).focus == 2u && Tap(page, 450, 138).buttons == 0); // a small row is chosen first
  CHECK(!Tap(page, 450, 132).focus && Tap(page, 450, 132).buttons == kAccept); // near the chosen one
  CHECK(Tap(page, 100, 132).focus == 2u);
}

static void TestDrag() {
  PageTaps taps;
  PageLayout page = Page(20);
  MenuFinger finger{100, 110, 100, 110, true, false};
  taps.Update(&finger, page);
  finger = {100, 110, 100, 150};
  CHECK(taps.Update(&finger, page).focus == 2u); // the choice goes with the finger
  page.focus = 2;
  finger.ends = true;
  CHECK(taps.Update(&finger, page).buttons == 0);

  page = Page(20, 1, 30); // a long list goes with the finger
  finger = {100, 190, 100, 190, true, false};
  taps.Update(&finger, page);
  finger = {100, 190, 100, 130};
  CHECK(taps.Update(&finger, page).focus == 4u);
  finger.y = 400;
  CHECK(taps.Update(&finger, page).focus == 0u);
}

// 12 rows of 50 units, of which the screen shows 300
static PageLayout List(const PageTaps& taps, std::size_t focus = 0) {
  PageLayout page;
  for (std::size_t i = 0; i < 12; ++i)
    if (const float top = 100 + static_cast<float>(i) * 50 - taps.Scroll(); top + 50 > 100 && top < 400)
      page.rows.push_back({i, top, top + 50, 340, 360, 540, Way::Value});
  page.viewTop = 100, page.viewBottom = 400, page.height = 600, page.step = 50;
  page.focus = focus, page.count = 12;
  return page;
}

static void TestScroll() {
  constexpr float kFrame = 1.0f / 60;
  PageTaps taps;
  const auto touch = [&](float startY, float y, bool begins, bool ends, float x = 200) {
    const MenuFinger finger{x, startY, x, y, begins, ends};
    return taps.Update(&finger, List(taps), kFrame);
  };
  touch(350, 350, true, false);
  for (float y = 340; y >= 250; y -= 10)
    CHECK(!touch(350, y, false, false).focus); // the choice stays
  const float dragged = taps.Scroll();
  CHECK(dragged > 60 && dragged <= 100);
  const PageTaps::Wish end = touch(350, 250, false, true);
  CHECK(!end.focus && end.buttons == 0);
  for (int i = 0; i < 10; ++i)
    taps.Update(nullptr, List(taps), kFrame);
  const float later = taps.Scroll();
  CHECK(later > dragged); // it runs on
  touch(200, 200, true, false);
  CHECK(!touch(200, 200, false, true).focus && taps.Scroll() == later); // this touch only stops it
  for (int i = 0; i < 10; ++i)
    taps.Update(nullptr, List(taps), kFrame);
  CHECK(taps.Scroll() == later);
  touch(130, 130, true, false);
  CHECK(touch(130, 130, false, true).focus == static_cast<std::size_t>((30 + later) / 50)); // the row that is there now
  touch(130, 130, true, false, 540);
  CHECK(touch(130, 130, false, true, 540).buttons == MenuButton::kRight); // the arrows of each row work at once

  for (int i = 0; i < 4; ++i) { // no farther than its ends
    touch(390, 390, true, false);
    touch(390, 110, false, false);
    touch(390, 110, false, false);
    touch(390, 100, false, true);
  }
  for (int i = 0; i < 300; ++i)
    taps.Update(nullptr, List(taps), kFrame);
  CHECK(taps.Scroll() == 300);
  taps.Update(nullptr, List(taps, 1), kFrame); // a button has chosen a row that is not seen
  CHECK(taps.Scroll() == 50);
  taps.Restart();
  CHECK(taps.Scroll() == 0);
}

static void TestQuestions() {
  PageLayout page = Page(40);
  page.isAsking = true;
  CHECK(!Tap(page, 100, 150).focus && !Tap(page, 250, 60).tab && Tap(page, 100, 460).buttons == MenuButton::kB);
  page.anywhere = MenuButton::kB; // while it waits for a key
  CHECK(Tap(page, 100, 150).buttons == MenuButton::kB);
}

int main() {
  TestLarge();
  TestBeside();
  TestSmall();
  TestDrag();
  TestScroll();
  TestQuestions();
  if (failures == 0)
    std::printf("All page tap tests passed\n");
  return failures == 0 ? 0 : 1;
}
