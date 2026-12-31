#include "menu/action_buttons.hpp"

#include "video/flying_camera.hpp"

#include <cctype>
#include <algorithm>
#include <utility>

namespace vexxed {
namespace {

enum Button { kY, kX, kA, kB, kStick = 6, kArrow = 7, kCrouch = 8, kPower = 9, kCameraStick = 10 }; // <1>, <2> and so on in a text

constexpr int kLedge = -1; // no text explains how he gets up from an edge

struct Special {
  std::string_view file; // the end of its name
  int number, button;
  TouchIcon icon;
};
constexpr Special kSpecials[] = {
    {"addendum.txm", 100, kA, TouchIcon::LongJump},     {"addendum.txm", 169, kA, TouchIcon::LongJump},  {"world1.txm", 12, kA, TouchIcon::LongJump},
    {"addendum.txm", 102, kA, TouchIcon::HighJump},     {"addendum.txm", 167, kA, TouchIcon::HighJump},  {"world1.txm", 10, kA, TouchIcon::HighJump},
    {"addendum.txm", 108, kPower, TouchIcon::Swim},     {"addendum.txm", 108, kB, TouchIcon::Swim}, // another button on the Xbox
    {"addendum.txm", kLedge, kA, TouchIcon::PullUp},
    {"addendum.txm", 109, kA, TouchIcon::Leap},         {"addendum.txm", 170, kA, TouchIcon::Leap},      {"addendum.txm", 170, kB, TouchIcon::LetGo},
    {"addendum.txm", 138, kB, TouchIcon::Uppercut},     {"addendum.txm", 168, kB, TouchIcon::Uppercut},  {"world1.txm", 11, kB, TouchIcon::Uppercut},
    {"addendum.txm", 139, kCrouch, TouchIcon::GroundBlast}, {"addendum.txm", 140, kB, TouchIcon::Kick},
    {"addendum.txm", 158, kPower, TouchIcon::Ignite},   {"addendum.txm", 158, kB, TouchIcon::Fireball},  {"addendum.txm", 159, kPower, TouchIcon::Ignite},
};

} // namespace

ActionPicture ActionInText(std::string_view file, int number, int button) {
  for (const Special& special : kSpecials)
    if (special.number == number && special.button == button && file.ends_with(special.file))
      return special.icon;
  switch (button) {
  case kA: return TouchIcon::Jump;
  case kB: return TouchIcon::Slash;
  case kCrouch: return TouchIcon::Crouch;
  case kPower: return TouchIcon::Claws;
  case kStick: return TouchSign::Stick;
  case kCameraStick: return TouchSign::Drag;
  case kArrow: return TouchSign::Right; // only in touch_texts
  default: return TouchSign::Tap;
  }
}

int PictureInText(Console disc, std::string_view file, int number, int button, bool isQuestion) {
  if (!controllerButtons || button > kB)
    return button;
  constexpr int kSwimText = 108; // on the other consoles, he swims with the button that attacks. Here it is always the one of the claws
  if (button == kB && number == kSwimText && file.ends_with("addendum.txm"))
    return kPower;
  using Label = ControllerButtons::Label;
  using Labels = std::array<Label, 4>;
  static constexpr Labels kGameCube{Label::Y, Label::X, Label::A, Label::B}, kXbox{Label::Y, Label::B, Label::A, Label::X},
      kPlayStation{Label::Triangle, Label::Circle, Label::Cross, Label::Square};
  const Labels& pictures = disc == Console::GameCube ? kGameCube : disc == Console::Xbox ? kXbox : kPlayStation;
  const std::uint8_t place = !isQuestion && button == kB ? controllerButtons->attack : controllerButtons->answers[static_cast<std::size_t>(button)];
  const auto same = std::find(pictures.begin(), pictures.end(), controllerButtons->labels[place]);
  return same != pictures.end() ? static_cast<int>(same - pictures.begin()) : place;
}

static bool HasName(std::string_view name, std::string_view wanted) {
  return std::ranges::equal(name, wanted, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
}

std::optional<LessonPicture> FindLessonPicture(std::string_view widget, std::string_view picture) {
  constexpr std::string_view kPictures = "\\fonts\\button";
  const std::size_t at = picture.find(kPictures);
  if (at == std::string_view::npos)
    return std::nullopt;
  int button = 0;
  for (const char digit : picture.substr(at + kPictures.size())) {
    if (digit < '0' || digit > '9')
      break;
    button = button * 10 + digit - '0';
  }
  constexpr int kLeftStick = 12; // only in these boxes
  if (button < 1 || button > kLeftStick)
    return std::nullopt;
  button = button == kLeftStick ? kStick : button - 1;
  static constexpr std::pair<std::string_view, int> kLessons[] = {{"_task1", 88},   {"_task3", 100},  {"_task4", 102},  {"_task5", 108}, {"_task7", 137},
                                                                  {"_task7b", 138}, {"_task7c", 139}, {"_task7d", 140}, {"_ledge", kLedge}};
  for (const auto& [name, number] : kLessons)
    if (widget.ends_with(name))
      return LessonPicture{number, button};
  return std::nullopt;
}

bool IsSlideSign(std::string_view widget) { return HasName(widget, "plus_widget_task4") || HasName(widget, "plus_widget_task7b") || HasName(widget, "comma_widget_task3"); }

bool IsLessonLabel(std::string_view widget) { return HasName(widget, "move_widget_task1") || HasName(widget, "hold_widget_task1"); }
bool IsLessonDown(std::string_view widget) { return HasName(widget, "down_widget_task5"); }

ActionPicture ActionOfAnswer(int choice) { return choice == 3 ? TouchIcon::Use : TouchIcon::LetGo; }

std::uint32_t MenuButtonOn(std::string_view picture) {
  static constexpr std::pair<std::string_view, std::uint32_t> kPictures[] = {
      {"osg_bf_a.", MenuButton::kA | MenuButton::kStart}, {"osg_bf_bbutton.", MenuButton::kB | MenuButton::kBack},
      {"osg_bf_x.", MenuButton::kX}, {"osg_bf_y.", MenuButton::kY},
      {"osg_bf_ltrig", MenuButton::kL}, {"osg_bf_rtrig", MenuButton::kR},
      {"arrow_up.", MenuButton::kUp}, {"arrow_down.", MenuButton::kDown}}; // small arrows above and below a list
  for (const auto& [name, button] : kPictures)
    if (picture.find(name) != std::string_view::npos)
      return button;
  return 0;
}

ActionPicture ActionInLevel() { return showsPlayButtons ? ActionPicture(TouchIcon::Jump) : ActionPicture(TouchSign::Tap); }

// An open hand takes, one that lets go leaves. X deletes something on the pages of the port, and Y makes a mod stronger.
ActionPicture ActionInMenu(std::uint32_t button) {
  if ((button & MenuButton::kA) != 0)
    return TouchIcon::Use;
  if ((button & MenuButton::kB) != 0)
    return TouchIcon::LetGo;
  if ((button & MenuButton::kX) != 0)
    return TouchIcon::Throw;
  if ((button & MenuButton::kY) != 0)
    return TouchIcon::Ignite;
  return (button & MenuButton::kL) != 0 ? TouchSign::Left : TouchSign::Right;
}

} // namespace vexxed
