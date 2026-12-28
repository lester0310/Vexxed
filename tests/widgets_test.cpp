// Tests of where the texts and pictures of a menu are, and which is next to which.
#include "link_builder.hpp"
#include "menu/widgets.hpp"

#include <cmath>
#include <cstdio>
#include <memory>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

static std::size_t Add(LinkedLevel& level, Vector position, std::array<float, 3> scale, Parts settings) {
  LinkedLevel::Object& object = level.objects.emplace_back();
  auto type = std::make_shared<LinkedLevel::Type>();
  type->code = "Widget";
  type->widget = Group("actor_variables", {});
  object.type = type;
  object.position = position;
  object.scale = scale;
  object.widget = Group("actor_variables", std::move(settings));
  return level.objects.size() - 1;
}

int main() {
  LinkedLevel level;
  level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>();
  const auto top = Add(level, {0, 12, 1}, {16, 6, 1}, {Value("w_sp", 1), Words("w_bm", "Textures\\A.tga")});
  const auto middle = Add(level, {0, 0, 2}, {16, 6, 1}, {Value("w_sp", 1)});
  const auto silent = Add(level, {0, -6, 3}, {16, 6, 1}, {});
  const auto bottom = Add(level, {0, -12, 0}, {16, 6, 1}, {Value("w_sp", 1)});
  const auto aside = Add(level, {-24, -3, 0}, {8, 6, 1},
                         {Value("w_sp", 1), Value("w_sub", 1), Words("w_subm", "#A"), Words("w_suhf", "data\\history\\a.hst"), Value("w_suhi", 2),
                          Value("w_sub", 1), Words("w_subm", "#B"), Words("w_suhf", "data\\history\\b.hst"), Value("w_suhi", 5)});
  Widgets widgets(level, [](const Widget&) { return Widgets::Writing{}; });
  LevelLinks links(level);
  CHECK(widgets.All().size() == 5);
  const Widget* multi = widgets.Find(aside);
  CHECK(multi && multi->substitutions.size() == 2 && multi->substitutions[0].marker == "#A" && multi->substitutions[0].number == 2 &&
        multi->substitutions[1].marker == "#B" && multi->substitutions[1].number == 5);

  const Widget::Box box = widgets.Place(*widgets.Find(top), links); // the level is 64 wide and 48 high, the screen 640 x 480
  CHECK(Near(box.width, 160) && Near(box.height, 60) && Near(box.left, 240) && Near(box.top, 90));

  using Way = LevelLinks::FocusWay;
  const auto find = [&](std::size_t from, Way way, bool goesAround = false) { return widgets.FindFocus(from, way, 0, goesAround, links); };
  CHECK(find(top, Way::Down) == middle && find(middle, Way::Up) == top);
  CHECK(find(middle, Way::Down) == bottom); // not `silent`, which cannot have the focus
  CHECK(find(bottom, Way::Down) == LevelLinks::kNone && find(bottom, Way::Down, true) == top && find(top, Way::Up, true) == bottom);
  CHECK(find(middle, Way::Left) == aside); // beside a part of it
  widgets.SetFocusable(silent, true);
  CHECK(find(middle, Way::Down) == silent);
  widgets.SetFocusable(middle, false);
  CHECK(find(top, Way::Down) == silent);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
