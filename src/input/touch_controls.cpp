#include "input/touch_controls.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

constexpr float kDeadzone = 0.12f;      // of the way of the stick
constexpr float kDegrees = 0.3f;        // of the camera, for each unit that a finger moves
constexpr float kReach = 1.2f;          // a finger is not exact: how much larger a button is than its picture
constexpr float kDegree = 0.01745329f;
// After a flick the game must see Crouch and the other button together, and then Crouch let go: held any longer, he would skid after
// landing, and a second slash would be an uppercut.
constexpr int kCrouchFrames = 2;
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

void TouchControls::Shake(float strength, int milliseconds) {
  if (m_style == Style::Phone && (!m_buzz || strength >= m_buzz->strength))
    m_buzz = Buzz{strength, milliseconds};
}

void TouchControls::SetHints(const TouchHints& hints) {
  if (hints.isBurning && !m_hints.isBurning && hints.hasVexx && m_hints.hasVexx)
    Shake(1, 70); // the claws take fire
  const bool changes = hints.canFly != m_hints.canFly;
  m_hints = hints;
  if (changes)
    Arrange();
}

void TouchControls::SetStyle(Style style) {
  if (std::exchange(m_style, style) == style)
    return;
  LetGo();
  Arrange();
}

void TouchControls::SetSize(float size) {
  if (std::exchange(m_size, std::clamp(size, 0.4f, 1.6f)) != m_size)
    Arrange();
}

void TouchControls::Arrange() {
  const float left = m_safe.left, right = m_safe.right, top = m_safe.top, bottom = m_safe.bottom;
  if (m_mode == Mode::Play && m_style == Style::Classic) {
    m_places = {{TouchButton::Jump, right - 62, bottom - 62, 38},     {TouchButton::Attack, right - 148, bottom - 50, 34},
                {TouchButton::Claws, right - 136, bottom - 130, 30},  {TouchButton::Crouch, right - 56, bottom - 152, 30},
                {TouchButton::Look, right - 212, bottom - 108, 24},   {TouchButton::Pause, (left + right) / 2, top + 28, 20}};
    if (m_hints.canFly)
      m_places.push_back({TouchButton::Fly, right - 56, bottom - 218, 26});
    return;
  }
  if (m_style == Style::Phone && m_mode != Mode::Play) { // the menus are tapped themselves
    m_places.clear();
    return;
  }
  if (m_mode == Mode::Play) {
    // The big Attack in the middle. Crouch is in the corner, where the thumb rests: a flick up is Jump, up and to the left is Attack.
    const auto at = [&](TouchButton button, float fromRight, float fromBottom, float radius) {
      return Place{button, right - fromRight * m_size, bottom - fromBottom * m_size, radius * m_size};
    };
    m_places = {at(TouchButton::Attack, 160, 120, 57), at(TouchButton::Jump, 53, 179, 40),   at(TouchButton::Crouch, 60, 72, 40),
                at(TouchButton::Claws, 261, 65, 39),   at(TouchButton::Camera, 212, 205, 21), at(TouchButton::Look, 149, 220, 21),
                {TouchButton::Pause, (left + right) / 2, top + 28, 20}};
    if (m_hints.canFly) // above Jump
      m_places.push_back(at(TouchButton::Fly, 72, 256, 28));
    return;
  }
  const float x = left + 90, y = bottom - 92;
  m_places = {{TouchButton::Up, x, y - 48, 27},  {TouchButton::Down, x, y + 48, 27},  {TouchButton::Left, x - 48, y, 27},
              {TouchButton::Right, x + 48, y, 27}, {TouchButton::A, right - 56, bottom - 74, 34}, {TouchButton::B, right - 132, bottom - 50, 30},
              {TouchButton::X, right - 62, bottom - 150, 23}};
  if (m_mode == Mode::Page)
    m_places.insert(m_places.end(), {{TouchButton::Y, right - 124, bottom - 126, 23}, {TouchButton::L, left + 60, top + 34, 23}, {TouchButton::R, right - 60, top + 34, 23}});
}

const TouchControls::Place* TouchControls::PlaceOf(TouchButton button) const {
  for (const Place& place : m_places)
    if (place.button == button)
      return &place;
  return nullptr;
}

// The nearer of Jump and Attack wins, by the direction alone. Between the two there is a band where a flick is neither, so that an
// unclear one does nothing rather than the wrong move.
std::optional<TouchControls::Flick> TouchControls::FlickOf(const Finger& one, float x, float y) const {
  const Place *const crouch = PlaceOf(TouchButton::Crouch), *const jump = PlaceOf(TouchButton::Jump), *const attack = PlaceOf(TouchButton::Attack);
  if (m_style != Style::Phone || m_mode != Mode::Play || !m_hints.canFlick || !crouch || !jump || !attack)
    return std::nullopt;
  Flick out{one.startX, one.startY, x, y, std::nullopt, 0};
  const float dx = x - one.startX, dy = y - one.startY, moved = std::hypot(dx, dy);
  if (moved < 4 * m_size) // the thumb shakes
    return out;
  struct Way {
    TouchButton button;
    float x, y, length, off;
  };
  const auto wayTo = [&](const Place& place) {
    const float wx = place.x - crouch->x, wy = place.y - crouch->y, length = std::hypot(wx, wy);
    return Way{place.button, wx, wy, length, std::acos(std::clamp((dx * wx + dy * wy) / (moved * length), -1.0f, 1.0f)) / kDegree};
  };
  const Way toJump = wayTo(*jump), toAttack = wayTo(*attack), &nearer = toJump.off <= toAttack.off ? toJump : toAttack;
  const float apart = std::acos(std::clamp((toJump.x * toAttack.x + toJump.y * toAttack.y) / (toJump.length * toAttack.length), -1.0f, 1.0f)) / kDegree;
  const bool isBetween = toJump.off + toAttack.off < apart + 1;
  if (nearer.off > (isBetween ? apart / 2 - m_rule.band : m_rule.outside))
    return out;
  out.aim = nearer.button;
  out.done = moved / std::max(nearer.length * m_rule.length, m_rule.least * m_size);
  return out;
}

std::optional<TouchControls::Flick> TouchControls::GetFlick() const {
  for (const Finger& one : m_fingers)
    if (one.role == Role::Button && one.button == TouchButton::Crouch)
      if (const auto flick = FlickOf(one, one.x, one.y))
        return flick;
  return std::nullopt;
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
  const Place* place = wasShown ? Find(x, y) : nullptr; // nobody presses a button that is not there yet
  if (m_style == Style::Phone && m_mode == Mode::Play && !m_hints.answers.empty() && (!place || m_hints.isWatching)) {
    for (const TouchAnswer& answer : m_hints.answers)
      if (x >= answer.left && x <= answer.right && y >= answer.top && y <= answer.bottom) {
        constexpr TouchButton kButtons[] = {TouchButton::Y, TouchButton::X, TouchButton::Jump, TouchButton::B}; // not A, which is also Start
        one.role = Role::Button;
        one.button = kButtons[answer.choice - 1];
        m_tapped.set(static_cast<std::size_t>(one.button));
        Shake(0.4f, 15);
        break;
      }
    if (one.role == Role::Button || !place || place->button != TouchButton::Pause) {
      m_fingers.push_back(one);
      return;
    }
  }
  const bool watches = m_style == Style::Phone && m_mode == Mode::Play && (m_hints.isWatching || !m_hints.hasVexx);
  if (watches && place && (place->button != TouchButton::Pause || !m_hints.hasVexx))
    place = nullptr; // it is not shown
  if (watches && !place) { // a tap anywhere is A, for a message that waits, and skips a movie
    one.role = Role::Button;
    m_tapped.set(static_cast<std::size_t>(TouchButton::Jump));
    m_tappedAnywhere = true;
  } else if (place) {
    Shake(0.4f, 15);
    one.role = Role::Button;
    one.button = place->button;
    one.swims = place->button == TouchButton::Attack && m_style == Style::Phone && m_mode == Mode::Play && m_hints.attackSwims;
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
    } else if (one.role == Role::Stick && m_style == Style::Phone) { // it follows a thumb that goes past its edge, so the thumb never runs off it
      const float dx = x - one.startX, dy = y - one.startY, length = std::hypot(dx, dy);
      if (length > kStickRadius) {
        one.startX += dx * (1 - kStickRadius / length);
        one.startY += dy * (1 - kStickRadius / length);
      }
    } else if (one.role == Role::Button && one.button == TouchButton::Crouch && !one.flicked) {
      if (const auto flick = FlickOf(one, x, y); flick && flick->aim && flick->done >= 1) {
        // From now on the finger is on the other button, and holds it: a held Jump goes higher.
        one.button = *flick->aim;
        one.flicked = true;
        m_tapped.set(static_cast<std::size_t>(one.button));
        m_crouchLeft = kCrouchFrames;
        m_lastFlick = one.button;
        Shake(0.8f, 30);
        ++m_flicks;
      }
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
  m_crouchLeft = 0;
  m_tappedAnywhere = false;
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
  if (m_style == Style::Classic)
    return Stick{m_safe.left + 136, m_safe.bottom - 96, 0, 0, false}; // beside the dial with Vexx's health
  return Stick{m_safe.left + 104, m_safe.bottom - 100, 0, 0, false}; // that dial is in the upper right corner meanwhile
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
  controls.flyByAxes |= m_style == Style::Classic && isDown(TouchButton::Jump); // on a phone, Jump rises
  hold(TouchButton::Jump, MenuButton::kA);
  controls.attack |= isNew(TouchButton::Attack);
  controls.attackHeld |= isDown(TouchButton::Attack);
  controls.flyFast |= isDown(TouchButton::Attack);
  hold(TouchButton::Attack, MenuButton::kB | MenuButton::kBack);
  controls.crouchHeld |= isDown(TouchButton::Crouch) || m_crouchLeft > 0;
  m_crouchLeft = std::max(m_crouchLeft - 1, 0);
  hold(TouchButton::Crouch, MenuButton::kL);
  // In the original one button lights the claws, turns the camera and swims. Here these are three: the power button, Camera, and Attack
  // while he is in water. A finger is always a full press, so he cannot swim slowly.
  controls.claws |= isNew(TouchButton::Claws);
  hold(TouchButton::Claws, MenuButton::kR);
  controls.goBehind |= isNew(m_style == Style::Classic ? TouchButton::Claws : TouchButton::Camera);
  controls.confirm |= std::exchange(m_tappedAnywhere, false);
  if (m_style == Style::Classic ? isDown(TouchButton::Claws) : std::any_of(m_fingers.begin(), m_fingers.end(), [](const Finger& one) { return one.role == Role::Button && one.button == TouchButton::Attack && one.swims; }))
    controls.swim = 1;
  const TouchButton rises = m_style == Style::Classic ? TouchButton::Claws : TouchButton::Jump;
  if (isDown(rises) || isDown(TouchButton::Crouch))
    controls.flyUp = isDown(rises) ? 1.0f : -1.0f;
  controls.flyToggle |= isNew(TouchButton::Fly);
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
