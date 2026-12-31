// Tests of fingers on the menus of the game.
#include "link_builder.hpp"
#include "menu/menu_taps.hpp"
#include "video/flying_camera.hpp"

#include <cstdio>
#include <memory>
#include <string>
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

static void TestStart() { // in the pause menu, Start goes on with the game, and A chooses "Quit"
  Menu menu;
  Parts links = TakesFocus(1);
  links.push_back(LinkOf(Cause("CoBu", {Value("any", MenuButton::kA)}), {Event("Play sound")}));
  const auto quit = menu.Add({0, 0, 0}, {16, 6, 1}, {Value("w_sp", 1)}, std::move(links));
  const auto other = menu.Add({0, 12, 0}, {16, 6, 1}, {Value("w_sp", 1)}); // knows neither
  menu.Begin(quit);
  const auto left = WithoutNeedlessStart({kAccept, 0, kAccept}, *menu.links);
  CHECK(left.pressed == MenuButton::kA && left.held == MenuButton::kA);
  CHECK(WithoutNeedlessStart({MenuButton::kStart, 0, MenuButton::kStart}, *menu.links).pressed == MenuButton::kStart);
  CHECK(menu.links->GiveFocus(other, menu.output) && WithoutNeedlessStart({kAccept, 0, kAccept}, *menu.links).pressed == kAccept);
}

static void TestHearts() {
  Menu menu;
  const auto special = [](int number) { return Event("jscase", {Value("targetid", 1), Value("sc", number)}); };
  const auto chooser =
      menu.Add({0, 20, 0}, {4, 4, 1}, {},
           {LinkOf(Cause("Setup"), {Event("Controller", {Value("targetid", 1), Value("tact", 1)}), special(0)}),
            LinkOf(Cause("CoBu", {Value("any", MenuButton::kRight)}), {special(7), special(0)})});
  menu.level.objects[chooser].counters = 3;
  menu.Add({-28, -20, 0}, {2, 2, 1}, {Words("w_bm", "Textures\\osg_bf_a.tga")});
  for (int heart = 1; heart <= 10; ++heart)
    for (const char* const color : {"Heart", "Black"}) {
      const auto object = menu.Add({static_cast<float>(5 * heart - 27), 4, 0}, {6, 6, 1}, {Words("w_bm", "Textures\\heart.tga")});
      menu.level.objects[object].name = color + std::to_string(heart);
    }
  menu.Begin(LevelLinks::kNone);
  CHECK(menu.links->CountShownHearts() == 10 && menu.links->ChosenHeart() == 1);
  const auto tap = [&](int heart) {
    const Widget::Box box = menu.widgets->Place(*menu.widgets->Find(menu.links->HeartObjects(heart)[1]), *menu.links);
    const float x = box.left + box.width / 2, y = box.top + box.height / 2;
    const std::uint32_t first = menu.Feel({x, y, x, y, true, false});
    menu.links->SetButtons({first, 0, first});
    menu.links->Update(1 / 60.0f, nullptr, 0.5f, menu.output);
    menu.links->SetButtons({});
    return std::pair(first, menu.Feel({x, y, x, y, false, true}));
  };
  for (const int heart : {4, 10, 1, 7}) {
    CHECK(tap(heart) == std::pair(MenuButton::kRight, 0u) && menu.links->ChosenHeart() == heart); // the first tap only goes there
    CHECK(tap(heart) == std::pair(0u, kAccept) && menu.links->ChosenHeart() == heart);
  }
  CHECK(menu.Tap(320, 400) == 0 && menu.links->ChosenHeart() == 7); // far below them
}

int main() {
  TestStart();
  TestHearts();
  TestEntries();
  TestSlider();
  TestWaiting();
  TestNoController();
  if (failures == 0)
    std::printf("All menu tap tests passed\n");
  return failures == 0 ? 0 : 1;
}
