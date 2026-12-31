// Tests of fingers on the menus of the game.
#include "link_builder.hpp"
#include "menu/action_buttons.hpp"
#include "menu/menu_taps.hpp"
#include "menu/touch_texts.hpp"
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

// "Accept" and "Back" are not there for a finger, but "Listen" is, which is no entry
static void TestHints() {
  Menu menu;
  const auto accept = menu.Add({-24, -18, 0}, {2, 2, 1}, {Words("w_bm", "Textures\\osg_bf_a.tga")});
  const auto words = menu.Add({-21, -18, 0}, {2, 2, 1}, {Words("w_tmf", "$\\Data\\Text\\FrontEnd.txm"), Value("w_tmn", 1)});
  const auto back = menu.Add({24, -18, 0}, {2, 2, 1}, {Words("w_bm", "Textures\\osg_bf_bbutton.tga")});
  menu.Add({0, 5, 0}, {2.5f, 1, 1}, {Words("w_bm", "Textures\\Arrow_UP.tga")});
  menu.Begin(LevelLinks::kNone);
  tapsMenus = true;
  const auto hidden = FindNeedlessHints(*menu.widgets, *menu.links);
  CHECK(hidden == (std::vector<std::size_t>{accept, words, back}));
  CHECK(menu.Tap(80, 420) == 0 && menu.Tap(560, 420) == 0 && menu.Tap(320, 190) == MenuButton::kUp);
  tapsMenus = false;
  CHECK((menu.Tap(80, 420) & MenuButton::kA) != 0 && (menu.Tap(560, 420) & MenuButton::kB) != 0);

  Menu diary;
  diary.Add({-24, -18, 0}, {2, 2, 1}, {Words("w_bm", "Textures\\osg_bf_a.tga")});
  diary.Add({-21, -18, 0}, {2, 2, 1}, {Words("w_tmf", "$\\Data\\Text\\ADDENDUM.txm"), Value("w_tmn", 28)});
  diary.Begin(LevelLinks::kNone);
  tapsMenus = true;
  CHECK(FindNeedlessHints(*diary.widgets, *diary.links).empty() && (diary.Tap(80, 420) & MenuButton::kA) != 0);
  tapsMenus = false;
}

// In the app nothing says "Accept", so Back keeps a volume. Everywhere else it stays Back, such as in a question.
static void TestBack() {
  Menu menu;
  Parts links = TakesFocus(1);
  for (const std::uint32_t button : {MenuButton::kA, MenuButton::kB})
    links.push_back(LinkOf(Cause("CoBu", {Value("agc", button)}), {Event("Play sound")}));
  const auto question = menu.Add({0, 12, 0}, {16, 6, 1}, {Value("w_sp", 1)}, links);
  links = {links.begin() + 1, links.end()};
  links.push_back(LinkOf(Cause("CoBu", {Value("agc", MenuButton::kLeft), Value("c", 2)}), {Event("Play sound")}));
  const auto volume = menu.Add({0, 0, 0}, {30, 6, 1}, {Value("w_sp", 1)}, std::move(links));
  menu.Begin(question);
  constexpr std::uint32_t kBack = MenuButton::kB | MenuButton::kBack;
  const auto back = [&] { return WithBackThatKeeps({kBack, 0, kBack}, *menu.widgets, *menu.links); };
  tapsMenus = true;
  CHECK(back().pressed == kBack);
  CHECK(menu.links->GiveFocus(volume, menu.output) && back().pressed == MenuButton::kA && back().held == MenuButton::kA);
  tapsMenus = false;
  CHECK(back().pressed == kBack);
}

// The pictures of moves that take the place of the letters
static void TestActions() {
  CHECK(MenuButtonOn("data\\textures\\frontend\\controls\\osg_bf_a.tga") == (MenuButton::kA | MenuButton::kStart) && MenuButtonOn("osg_bf_dpadlr.tga") == 0);
  CHECK(ActionInMenu(MenuButton::kA | MenuButton::kStart) == ActionPicture(TouchIcon::Use) && ActionInMenu(MenuButton::kB | MenuButton::kBack) == ActionPicture(TouchIcon::LetGo));
  CHECK(ActionInMenu(MenuButton::kL) == ActionPicture(TouchSign::Left) && ActionInMenu(MenuButton::kR) == ActionPicture(TouchSign::Right));
  const std::string file = "data\\text\\addendum.txm"; // the texts of the training
  CHECK(ActionInText(file, 88, 2) == ActionPicture(TouchIcon::Jump) && ActionInText(file, 102, 2) == ActionPicture(TouchIcon::HighJump));
  CHECK(ActionInText(file, 137, 3) == ActionPicture(TouchIcon::Slash) && ActionInText(file, 138, 3) == ActionPicture(TouchIcon::Uppercut));
  CHECK(ActionInText(file, 138, 8) == ActionPicture(TouchIcon::Crouch) && ActionInText(file, 139, 8) == ActionPicture(TouchIcon::GroundBlast));
  CHECK(ActionInText("", 0, 2) == ActionPicture(TouchIcon::Jump) && ActionInText("", 138, 3) == ActionPicture(TouchIcon::Slash)); // of a mod
  CHECK(ActionInText(file, 77, 6) == ActionPicture(TouchSign::Stick) && ActionInText(file, 152, 10) == ActionPicture(TouchSign::Drag));
}

static void TestPicturesInTexts() {
  using Label = ControllerButtons::Label;
  constexpr std::string_view kFile = "data\\text\\addendum.txm";
  constexpr int kY = 0, kX = 1, kA = 2, kB = 3, kR = 9;
  controllerButtons.reset();
  CHECK(PictureInText(Console::Xbox, kFile, 108, kB, false) == kB); // keys swim with the one that attacks

  ControllerButtons xbox{{Label::Y, Label::B, Label::A, Label::X}, {0, 1, 2, 3}, 1}; // Aurora: X of the GameCube is to the right
  controllerButtons = xbox;
  CHECK(PictureInText(Console::Xbox, kFile, 108, kB, false) == kR && PictureInText(Console::Xbox, kFile, 107, kB, false) == 1);
  CHECK(PictureInText(Console::GameCube, kFile, 107, kB, false) == kB); // its picture of a B
  CHECK(PictureInText(Console::GameCube, kFile, 107, kA, false) == kA && PictureInText(Console::GameCube, kFile, 107, kR, false) == kR);
  CHECK(PictureInText(Console::GameCube, kFile, 107, kB, true) == kX && PictureInText(Console::GameCube, kFile, 107, kY, true) == kY); // answers

  controllerButtons = ControllerButtons{{Label::Triangle, Label::Circle, Label::Cross, Label::Square}, {0, 3, 2, 1}, 3};
  CHECK(PictureInText(Console::PlayStation2, kFile, 107, kB, false) == 3);
  CHECK(PictureInText(Console::GameCube, kFile, 107, kB, false) == 3); // no such sign there: the same place
  controllerButtons.reset();
}

static void TestLessons() {
  const auto pictureOf = [](const char* widget, const char* picture) {
    const auto lesson = FindLessonPicture(widget, std::string("data\\textures\\onscreengraphics\\fonts\\") + picture);
    return lesson ? ActionInText(kLessonTexts, lesson->number, lesson->button) : ActionPicture(TouchSign::Tap);
  };
  CHECK(pictureOf("left_stick_widget_task1", "button12.tga") == ActionPicture(TouchSign::Stick));
  CHECK(pictureOf("a_widget_task1", "button3.tga") == ActionPicture(TouchIcon::Jump) && pictureOf("a_widget_task3", "button3.tga") == ActionPicture(TouchIcon::LongJump));
  CHECK(pictureOf("a_widget_task4", "button3.tga") == ActionPicture(TouchIcon::HighJump) && pictureOf("l_widget_task4", "button9.tga") == ActionPicture(TouchIcon::Crouch));
  CHECK(pictureOf("r_widget_gc_task5", "button10_gc.tga") == ActionPicture(TouchIcon::Swim) && pictureOf("x_widget_task5", "button4.tga") == ActionPicture(TouchIcon::Swim));
  CHECK(pictureOf("x_widget_task7", "button4.tga") == ActionPicture(TouchIcon::Slash) && pictureOf("x_widget_task7b", "button4.tga") == ActionPicture(TouchIcon::Uppercut));
  CHECK(pictureOf("l_widget_task7c", "button9.tga") == ActionPicture(TouchIcon::GroundBlast) && pictureOf("x_widget_task7d", "button4.tga") == ActionPicture(TouchIcon::Kick));
  CHECK(pictureOf("a_widget_ledge", "button3.tga") == ActionPicture(TouchIcon::PullUp));
  CHECK(!FindLessonPicture("frame_widget", "data\\textures\\onscreengraphics\\fonts\\frame.tga"));
  CHECK(IsSlideSign("plus_widget_task4") && IsSlideSign("Comma_Widget_task3") && !IsSlideSign("comma_widget_task1"));

  constexpr std::string_view kFile = "data\\text\\addendum.txm";
  for (const int language : {2, 3, 4, 6, 7})
    for (const int number : {77, 88, 89, 100, 102, 108, 109, 137, 138, 139, 140, 152, 165, 166, 167, 168, 169, 170}) {
      const std::string text = TouchText(kFile, number, language);
      CHECK(!text.empty() && text.find('&') == std::string::npos); // every letter exists in the fonts of the game
      const auto slide = SlideIn(kFile, number);
      const std::string shown = slide == TouchButton::Jump ? "<9> <8> <3>" : "<9> <8> <4>";
      CHECK((text.find("<8>") != std::string::npos) == slide.has_value() && (!slide || text.find(shown) != std::string::npos));
    }
  CHECK(ShortTouchText("a<pause>b<pause>c") == "b<pause>c" && ShortTouchText("a<pause>b") == "a<pause>b" && ShortTouchText("a") == "a");
  CHECK(TouchText(kFile, 90, 2).empty() && !TapToStart(4).empty());
}

int main() {
  TestLessons();
  TestPicturesInTexts();

  TestActions();
  TestHints();
  TestBack();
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
