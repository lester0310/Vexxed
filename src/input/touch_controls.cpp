#include "input/touch_controls.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

constexpr float kDeadzone = 0.12f;      // of the way of the stick
constexpr float kDegrees = 0.3f;        // of the camera, for each unit that a finger moves
constexpr float kReach = 1.2f;          // a finger is not exact: how much larger a button is than its picture
bool IsWay(TouchButton button) { return button >= TouchButton::Up && button <= TouchButton::Right; }

} // namespace

void TouchControls::SetArea(const Area& window, const Area& safe) {
  m_window = window;
  m_safe = safe;
  Arrange();
}

void TouchControls::SetMode(Mode mode) {
  if (mode == m_mode)
    return;
  m_mode = mode;
  LetGo();
  Arrange();
}

void TouchControls::Arrange() {
  const float left = m_safe.left, right = m_safe.right, top = m_safe.top, bottom = m_safe.bottom;
  if (m_mode == Mode::Play) {
    m_places = {{TouchButton::Jump, right - 62, bottom - 62, 38},     {TouchButton::Attack, right - 148, bottom - 50, 34},
                {TouchButton::Claws, right - 136, bottom - 130, 30},  {TouchButton::Crouch, right - 56, bottom - 152, 30},
                {TouchButton::Look, right - 212, bottom - 108, 24},   {TouchButton::Pause, (left + right) / 2, top + 28, 20}};
    return;
  }
  const float x = left + 90, y = bottom - 92;
  m_places = {{TouchButton::Up, x, y - 48, 27},  {TouchButton::Down, x, y + 48, 27},  {TouchButton::Left, x - 48, y, 27},
              {TouchButton::Right, x + 48, y, 27}, {TouchButton::A, right - 56, bottom - 74, 34}, {TouchButton::B, right - 132, bottom - 50, 30},
              {TouchButton::X, right - 62, bottom - 150, 23}};
  if (m_mode == Mode::Page)
    m_places.insert(m_places.end(), {{TouchButton::Y, right - 124, bottom - 126, 23}, {TouchButton::L, left + 60, top + 34, 23}, {TouchButton::R, right - 60, top + 34, 23}});
}

const TouchControls::Place* TouchControls::Find(float x, float y) const {
  const Place* best = nullptr;
  float nearest = kReach;
  for (const Place& place : m_places)
    if (const float distance = std::hypot(x - place.x, y - place.y) / place.radius; distance < nearest) {
      nearest = distance;
      best = &place;
    }
  return best;
}

void TouchControls::Down(std::uint64_t finger, float x, float y) {
  if (m_use == Use::Never)
    return;
  const bool wasShown = IsShown();
  m_isShown = true;
  Cancel(finger); // in case its end was lost
  Finger one{finger, Role::Nothing, TouchButton::Jump, x, y, x, y};
  const auto isFree = [&](Role role) { return std::none_of(m_fingers.begin(), m_fingers.end(), [&](const Finger& other) { return other.role == role; }); };
  const Place* const place = wasShown ? Find(x, y) : nullptr; // nobody presses a button that is not there yet
  if (place) {
    one.role = Role::Button;
    one.button = place->button;
    m_tapped.set(static_cast<std::size_t>(place->button));
  } else if (m_mode != Mode::Play) {
    if (isFree(Role::Menu)) {
      one.role = Role::Menu;
      m_menuFinger = MenuFinger{x, y, x, y, true, false};
    }
  } else if (wasShown) {
    const Role role = x < (m_window.left + m_window.right) / 2 ? Role::Stick : Role::Camera;
    if (isFree(role))
      one.role = role;
  }
  m_fingers.push_back(one);
}

void TouchControls::Move(std::uint64_t finger, float x, float y) {
  for (Finger& one : m_fingers) {
    if (one.id != finger)
      continue;
    if (one.role == Role::Camera) {
      m_cameraRight += x - one.x;
      m_cameraUp -= y - one.y;
    } else if (one.role == Role::Button && IsWay(one.button)) { // the thumb slides over the cross
      if (const Place* const place = Find(x, y); place && IsWay(place->button) && place->button != one.button) {
        one.button = place->button;
        m_tapped.set(static_cast<std::size_t>(place->button));
      }
    }
    one.x = x;
    one.y = y;
    if (one.role == Role::Menu && m_menuFinger) {
      m_menuFinger->x = x;
      m_menuFinger->y = y;
    }
  }
}

void TouchControls::Up(std::uint64_t finger) {
  std::erase_if(m_fingers, [&](const Finger& one) {
    if (one.id == finger && one.role == Role::Menu && m_menuFinger)
      m_menuFinger->ends = true;
    return one.id == finger;
  });
}

void TouchControls::Cancel(std::uint64_t finger) {
  std::erase_if(m_fingers, [&](const Finger& one) {
    if (one.id == finger && one.role == Role::Menu)
      m_menuFinger.reset();
    return one.id == finger;
  });
}

std::optional<MenuFinger> TouchControls::TakeFinger() {
  const std::optional<MenuFinger> finger = m_menuFinger;
  if (m_menuFinger) {
    m_menuFinger->begins = false;
    if (m_menuFinger->ends)
      m_menuFinger.reset();
  }
  return finger;
}

void TouchControls::LetGo() {
  m_fingers.clear();
  m_tapped.reset();
  m_cameraRight = m_cameraUp = 0;
  m_menuFinger.reset();
}

void TouchControls::Hide() {
  m_isShown = false;
  if (!IsShown())
    LetGo();
}

bool TouchControls::IsHeld(TouchButton button) const {
  return std::any_of(m_fingers.begin(), m_fingers.end(), [&](const Finger& one) { return one.role == Role::Button && one.button == button; });
}

std::optional<TouchControls::Stick> TouchControls::GetStick() const {
  if (m_mode != Mode::Play)
    return std::nullopt;
  for (const Finger& one : m_fingers)
    if (one.role == Role::Stick) {
      const float x = one.x - one.startX, y = one.y - one.startY, length = std::hypot(x, y);
      const float part = length > kStickRadius ? kStickRadius / length : 1;
      return Stick{one.startX, one.startY, x * part, y * part, true};
    }
  return Stick{m_safe.left + 136, m_safe.bottom - 96, 0, 0, false}; // beside the dial with Vexx's health
}

void TouchControls::AddTo(CameraControls& controls, const ControlSettings& settings) {
  const auto isDown = [&](TouchButton button) { return m_tapped[static_cast<std::size_t>(button)] || IsHeld(button); };
  const auto isNew = [&](TouchButton button) { return m_tapped[static_cast<std::size_t>(button)]; };
  const auto hold = [&](TouchButton button, std::uint32_t menu) { controls.menu |= isDown(button) ? menu | MenuButton::kAny : 0; };
  if (const auto stick = GetStick(); stick && stick->isHeld) {
    const float length = std::hypot(stick->thumbX, stick->thumbY) / kStickRadius;
    if (length > kDeadzone) {
      const float part = std::min((length - kDeadzone) / (1 - kDeadzone), 1.0f) / length / kStickRadius;
      controls.right = std::clamp(controls.right + stick->thumbX * part, -1.0f, 1.0f);
      controls.forward = std::clamp(controls.forward - stick->thumbY * part, -1.0f, 1.0f);
    }
  }
  const float speed = kDegrees * static_cast<float>(settings.cameraSensitivity) / 100;
  controls.degreesRight += m_cameraRight * speed * (settings.invertCameraX ? -1.0f : 1.0f);
  controls.degreesUp += m_cameraUp * speed * (settings.invertCameraY ? -1.0f : 1.0f);

  // The same as those of a GameCube controller, also for the links of a level
  controls.jump |= isNew(TouchButton::Jump);
  controls.jumpHeld |= isDown(TouchButton::Jump);
  controls.fast |= isDown(TouchButton::Jump);
  controls.flyByAxes |= isDown(TouchButton::Jump);
  hold(TouchButton::Jump, MenuButton::kA);
  controls.attack |= isNew(TouchButton::Attack);
  controls.attackHeld |= isDown(TouchButton::Attack);
  controls.flyFast |= isDown(TouchButton::Attack);
  hold(TouchButton::Attack, MenuButton::kB | MenuButton::kBack);
  controls.crouchHeld |= isDown(TouchButton::Crouch);
  hold(TouchButton::Crouch, MenuButton::kL);
  controls.claws |= isNew(TouchButton::Claws);
  controls.goBehind |= isNew(TouchButton::Claws);
  if (isDown(TouchButton::Claws))
    controls.swim = 1;
  hold(TouchButton::Claws, MenuButton::kR);
  if (isDown(TouchButton::Claws) || isDown(TouchButton::Crouch))
    controls.flyUp = isDown(TouchButton::Claws) ? 1.0f : -1.0f;
  const bool hasBoth = isDown(TouchButton::Claws) && isDown(TouchButton::Crouch);
  controls.flyToggle |= hasBoth && !m_hadBoth;
  m_hadBoth = hasBoth;
  controls.look |= isNew(TouchButton::Look);
  hold(TouchButton::Look, MenuButton::kX);
  controls.confirm |= isNew(TouchButton::Pause) || isNew(TouchButton::A);
  controls.changePlaying |= isNew(TouchButton::Pause);
  hold(TouchButton::Pause, MenuButton::kStart);

  hold(TouchButton::Up, MenuButton::kUp);
  hold(TouchButton::Down, MenuButton::kDown);
  hold(TouchButton::Left, MenuButton::kLeft);
  hold(TouchButton::Right, MenuButton::kRight);
  hold(TouchButton::A, MenuButton::kA | MenuButton::kStart); // as Enter: some screens only know Start
  hold(TouchButton::B, MenuButton::kB | MenuButton::kBack);
  hold(TouchButton::X, MenuButton::kX);
  hold(TouchButton::Y, MenuButton::kY);
  hold(TouchButton::L, MenuButton::kL);
  hold(TouchButton::R, MenuButton::kR);
  m_tapped.reset();
  m_cameraRight = m_cameraUp = 0;
}

} // namespace vexxed
