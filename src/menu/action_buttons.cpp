#include "menu/action_buttons.hpp"

#include "video/flying_camera.hpp"

#include <utility>

namespace vexxed {
namespace {

enum Button { kY, kX, kA, kB, kStick = 6, kCrouch = 8, kPower = 9, kCameraStick = 10 }; // <1>, <2> and so on in a text

struct Special {
  std::string_view file; // the end of its name
  int number, button;
  TouchIcon icon;
};
constexpr Special kSpecials[] = {
    {"addendum.txm", 100, kA, TouchIcon::LongJump},     {"addendum.txm", 169, kA, TouchIcon::LongJump},  {"world1.txm", 12, kA, TouchIcon::LongJump},
    {"addendum.txm", 102, kA, TouchIcon::HighJump},     {"addendum.txm", 167, kA, TouchIcon::HighJump},  {"world1.txm", 10, kA, TouchIcon::HighJump},
    {"addendum.txm", 108, kPower, TouchIcon::Swim},     {"addendum.txm", 108, kB, TouchIcon::Swim}, // another button on the Xbox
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
  default: return TouchSign::Tap;
  }
}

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
