// Tests of fingers on the menus of the game.
#include "link_builder.hpp"
#include "menu/menu_taps.hpp"
#include "video/flying_camera.hpp"

#include <cstdio>
#include <memory>
#include <utility>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr std::uint32_t kAccept = MenuButton::kA | MenuButton::kStart;

struct Menu { // of 64 x 48; the middle of the screen is 0, 0
  LinkedLevel level;
  std::unique_ptr<Widgets> widgets;
  std::unique_ptr<LevelLinks> links;
  LevelLinks::Output output;
  MenuTaps taps;

  Menu() { level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>(); }
  std::size_t Add(Vector position, std::array<float, 3> scale, Parts settings, Parts own = {}) {
    LinkedLevel::Object& object = level.objects.emplace_back();
    auto type = std::make_shared<LinkedLevel::Type>();
    type->code = "Widget";
    type->widget = Group("actor_variables", {});
    object.type = type;
    object.id = static_cast<std::uint32_t>(level.objects.size() - 1);
    object.position = position;
    object.scale = scale;
    object.widget = Group("actor_variables", std::move(settings));
    object.links = ReadLinks(Group("actor", std::move(own)));
    return level.objects.size() - 1;
  }
  void Begin(std::size_t focus) {
    widgets = std::make_unique<Widgets>(level, [](const Widget&) { return Widgets::Writing{}; });
    links = std::make_unique<LevelLinks>(level);
    links->Update(1 / 60.0f, nullptr, 0.5f, output);
    CHECK(links->Focus() == focus);
  }
  std::uint32_t Feel(MenuFinger finger) { return taps.Update(&finger, *widgets, *links, output); }
  std::uint32_t Tap(float x, float y) { // down, still there, and up
    CHECK(Feel({x, y, x, y, true, false}) == 0 && Feel({x, y, x, y}) == 0);
    return Feel({x, y, x + 3, y, false, true});
  }
};

static Parts TakesFocus(int id) {
  return {LinkOf(Cause("Setup"), {Event("Controller", {Value("targetid", id), Value("tact", 1)}), Event("Focus.", {Value("targetid", id)})})};
}

static void TestEntries() {
  Menu menu;
  const auto top = menu.Add({0, 12, 0}, {16, 6, 1}, {Value("w_sp", 1)}, TakesFocus(1));
  const auto low = menu.Add({0, 0, 0}, {16, 6, 1}, {Value("w_sp", 1)});
  menu.Add({-40, 0, 0}, {16, 6, 1}, {Value("w_sp", 1)}); // waits beside the screen
  menu.Add({-28, -20, 0}, {2, 2, 1}, {Words("w_bm", "Textures\\osg_bf_bbutton.tga")});
  menu.Begin(top);
  CHECK(menu.Tap(320, 240) == kAccept && menu.links->Focus() == low);
  CHECK(menu.Tap(320, 120) == kAccept && menu.links->Focus() == top);
  CHECK(menu.Feel({320, 120, 320, 120, true, true}) == kAccept); // a tap within one frame
  CHECK(menu.Tap(5, 240) == 0 && menu.Tap(500, 240) == 0 && menu.links->Focus() == top); // nothing is there
  CHECK(menu.Tap(40, 440) == (MenuButton::kB | MenuButton::kBack) && menu.Tap(110, 445) == (MenuButton::kB | MenuButton::kBack)); // also its words

  CHECK(menu.Feel({320, 240, 320, 240, true, false}) == 0 && menu.links->Focus() == low);
  CHECK(menu.Feel({320, 240, 320, 400, false, true}) == 0); // the finger has gone away: no choice
  CHECK(menu.taps.Update(nullptr, *menu.widgets, *menu.links, menu.output) == 0);
}

static void TestSlider() {
  Menu menu;
  Parts links = TakesFocus(1);
  links.push_back(LinkOf(Cause("CoBu", {Value("agc", MenuButton::kLeft), Value("c", 2)}), {Event("Play sound")}));
  const auto slider = menu.Add({0, 0, 0}, {30, 6, 1}, {Value("w_sp", 1)}, std::move(links));
  menu.Add({0, 0, 1}, {2, 3, 1}, {Words("w_bm", "Textures\\pointer.tga")}); // at 320
  menu.Begin(slider);
  CHECK(menu.Feel({400, 240, 400, 240, true, false}) == MenuButton::kRight);
  CHECK(menu.Feel({400, 240, 250, 240}) == MenuButton::kLeft && menu.Feel({400, 240, 322, 240}) == 0);
  CHECK(menu.Feel({400, 240, 322, 240, false, true}) == 0); // A would close the page
  const auto wait = [&] { return menu.taps.Update(nullptr, *menu.widgets, *menu.links, menu.output); };
  CHECK(wait() == 0);
  CHECK(menu.Feel({400, 240, 400, 240, true, true}) == MenuButton::kRight && wait() == MenuButton::kRight); // it goes on after a tap
  for (int i = 0; i < 40; ++i)
    wait();
  CHECK(wait() == 0); // until it does not move any more
}

static void TestWaiting() { // "Press Start"
  Menu menu;
  menu.Add({0, 0, 0}, {30, 6, 1}, {Words("w_bm", "Textures\\title.tga")});
  menu.Begin(LevelLinks::kNone);
  CHECK(menu.Tap(-100, 50) == (kAccept | MenuButton::kAny));
}

static void TestNoController() { // the menu is busy, and the buttons do nothing either
  Menu menu;
  menu.Add({0, 0, 0}, {16, 6, 1}, {Value("w_sp", 1)});
  menu.Begin(LevelLinks::kNone);
  CHECK(menu.Tap(320, 240) == 0 && menu.links->Focus() == LevelLinks::kNone);
}

int main() {
  TestEntries();
  TestSlider();
  TestWaiting();
  TestNoController();
  if (failures == 0)
    std::printf("All menu tap tests passed\n");
  return failures == 0 ? 0 : 1;
}
