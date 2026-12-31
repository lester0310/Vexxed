#include "input_script.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>

namespace vexxed {
namespace {

struct Control {
  std::string_view name;
  float CameraControls::*number = nullptr;
  bool CameraControls::*held = nullptr;
  bool CameraControls::*pressed = nullptr;
  std::uint32_t menu = 0;
};
constexpr Control kControls[] = {
    {"forward", &CameraControls::forward}, {"right", &CameraControls::right}, {"up", &CameraControls::up},
    {"turnright", &CameraControls::turnRight}, {"turnup", &CameraControls::turnUp},
    {"jump", nullptr, &CameraControls::jumpHeld, &CameraControls::jump}, {"crouch", nullptr, &CameraControls::crouchHeld},
    {"swim", &CameraControls::swim},
    {"attack", nullptr, &CameraControls::attackHeld, &CameraControls::attack},
    {"claws", nullptr, nullptr, &CameraControls::claws},
    {"slowly", nullptr, &CameraControls::slowly}, {"fast", nullptr, &CameraControls::fast},
    {"confirm", nullptr, nullptr, &CameraControls::confirm},
    {"look", nullptr, nullptr, &CameraControls::look}, {"behind", nullptr, nullptr, &CameraControls::goBehind}, {"solids", nullptr, nullptr, &CameraControls::changeView},
    {"flyup", &CameraControls::flyUp}, {"flyfast", nullptr, &CameraControls::flyFast}, {"flyaxes", nullptr, &CameraControls::flyByAxes}, {"fly", nullptr, nullptr, &CameraControls::flyToggle},
    {"model", nullptr, nullptr, &CameraControls::changeModel},
    {"menuleft", nullptr, nullptr, nullptr, MenuButton::kLeft}, {"menuright", nullptr, nullptr, nullptr, MenuButton::kRight},
    {"menuup", nullptr, nullptr, nullptr, MenuButton::kUp}, {"menudown", nullptr, nullptr, nullptr, MenuButton::kDown},
    {"select", nullptr, nullptr, nullptr, MenuButton::kA}, {"back", nullptr, nullptr, nullptr, MenuButton::kB | MenuButton::kBack},
    {"start", nullptr, nullptr, nullptr, MenuButton::kStart}, {"menux", nullptr, nullptr, nullptr, MenuButton::kX}, {"menuy", nullptr, nullptr, nullptr, MenuButton::kY},
    {"menul", nullptr, nullptr, nullptr, MenuButton::kL}, {"menur", nullptr, nullptr, nullptr, MenuButton::kR}};

} // namespace

std::optional<InputScript> InputScript::Parse(std::string_view text, std::string& error) {
  InputScript script;
  std::istringstream lines{std::string(text)};
  std::string line;
  for (int number = 1; std::getline(lines, line); ++number) {
    line.erase(std::min(line.find('#'), line.size()));
    std::istringstream words(line);
    std::string name, rest;
    Line out{0, 0, -1, 1};
    if (!(words >> std::ws) || words.eof())
      continue;
    const bool isValid = static_cast<bool>(words >> out.from >> out.to >> name);
    if (isValid && name == "finger") {
      Finger finger{out.from, out.to, 0, 0, 0, 0};
      words >> finger.x1 >> finger.y1;
      if (!words.fail() && (words.eof() || (words >> std::ws).eof()))
        finger.x2 = finger.x1, finger.y2 = finger.y1;
      else
        words >> finger.x2 >> finger.y2;
      if (words.fail() || words >> rest || !(finger.to > finger.from)) {
        error = "line " + std::to_string(number) + " of the input is not valid: " + line;
        return std::nullopt;
      }
      script.m_fingers.push_back(finger);
      continue;
    }
    for (std::size_t i = 0; i < std::size(kControls); ++i) {
      if (kControls[i].name == name)
        out.control = static_cast<int>(i);
    }
    if (isValid && !words.eof() && !(words >> std::ws).eof())
      words >> out.value;
    if (!isValid || words.fail() || words >> rest || out.control < 0 || !(out.to > out.from) || std::fabs(out.value) > 1) {
      error = "line " + std::to_string(number) + " of the input is not valid: " + line;
      return std::nullopt;
    }
    script.m_lines.push_back(out);
  }
  return script;
}

void InputScript::MoveFingers(TouchControls& touch, const TouchControls::Area& window, float before, float now) const {
  for (std::size_t i = 0; i < m_fingers.size(); ++i) {
    const Finger& finger = m_fingers[i];
    if (now < finger.from || before >= finger.to)
      continue;
    const float part = std::clamp((now - finger.from) / (finger.to - finger.from), 0.0f, 1.0f);
    const float x = std::lerp(window.left, window.right, std::lerp(finger.x1, finger.x2, part));
    const float y = std::lerp(window.top, window.bottom, std::lerp(finger.y1, finger.y2, part));
    if (before < finger.from)
      touch.Down(i + 1, std::lerp(window.left, window.right, finger.x1), std::lerp(window.top, window.bottom, finger.y1));
    touch.Move(i + 1, x, y);
    if (now >= finger.to)
      touch.Up(i + 1);
  }
}

CameraControls InputScript::At(float before, float now) const {
  CameraControls controls;
  for (const Line& line : m_lines) {
    if (now < line.from || now >= line.to)
      continue;
    const Control& control = kControls[line.control];
    if (control.number)
      controls.*control.number = line.value;
    if (control.held)
      controls.*control.held = true;
    if (control.menu != 0)
      controls.menu |= control.menu | MenuButton::kAny;
    if (control.pressed && before < line.from)
      controls.*control.pressed = true;
  }
  return controls;
}

} // namespace vexxed
