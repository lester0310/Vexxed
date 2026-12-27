#include "camera_input.hpp"

#include <SDL3/SDL_mouse.h>
#include <aurora/aurora.h>
#include <dolphin/pad.h>

#include <algorithm>
#include <utility>

namespace vexxed {

CameraInput::CameraInput(bool catchesMouse) : m_catchesMouse(catchesMouse) { PADInit(); }

const char* CameraInput::Help() {
  return "Fly through the level:\n"
         "  Keyboard    W A S D move, E and Q up and down, arrow keys look around, Shift faster, R back to the start,\n"
         "              C walls stop the camera or not, V show the solid surfaces, F frame times\n"
         "  Mouse       click into the window to look around, Escape frees the pointer, wheel changes the speed\n"
         "  Controller  left stick moves, right stick looks around, R and L up and down, A faster, Y back to the start,\n"
         "              B walls, X solid surfaces\n";
}

const char* CameraInput::PlayHelp() {
  return "Play as Vexx:\n"
         "  Keyboard    W A S D move, Shift walks, Space jumps, E attacks and swims, Q crouches and dives, arrow keys turn the camera, Tab puts it behind him, R back to the start,\n"
         "              P fly through the level with the camera, or play again, V show the solid surfaces, F frame times\n"
         "  Mouse       turns the camera; Escape frees the pointer, a click into the window catches it again\n"
         "  Controller  left stick moves, A jumps, B attacks, L crouches and dives, R swims and puts the camera behind him, right stick turns the camera, Y back to the start, Start flies or plays,\n"
         "              X solid surfaces\n";
}

const char* CameraInput::MenuHelp() {
  return "In the menus:\n"
         "  Keyboard    arrow keys choose, Enter or Space selects, Escape or Backspace goes back; while playing, Escape or Enter pauses\n"
         "  Controller  D-pad or left stick chooses, A selects, B goes back, Start begins and pauses\n";
}

void CameraInput::CatchMouse(bool isCaught) {
  if (isCaught == m_hasMouse || (isCaught && !m_catchesMouse))
    return;
  // If the system does not allow it, the camera can still be turned by dragging.
  m_hasMouse = SDL_SetWindowRelativeMouseMode(aurora_get_window(), isCaught) && isCaught;
}

void CameraInput::Handle(const SDL_Event& event) {
  constexpr float kDegrees = 0.2f; // for each point that the mouse moves
  switch (event.type) {
  case SDL_EVENT_KEY_DOWN:
    if (event.key.repeat || (event.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT)) != 0 ||
        event.key.scancode >= SDL_SCANCODE_COUNT)
      break;
    if (event.key.scancode == SDL_SCANCODE_ESCAPE)
      CatchMouse(false);
    m_held.set(event.key.scancode);
    m_reset = m_reset || event.key.scancode == SDL_SCANCODE_R;
    m_walls = m_walls || event.key.scancode == SDL_SCANCODE_C;
    m_view = m_view || event.key.scancode == SDL_SCANCODE_V;
    m_playing = m_playing || event.key.scancode == SDL_SCANCODE_P;
    m_times = m_times || event.key.scancode == SDL_SCANCODE_F;
    m_look = m_look || event.key.scancode == SDL_SCANCODE_Z;
    m_claws = m_claws || event.key.scancode == SDL_SCANCODE_G;
    m_behind = m_behind || event.key.scancode == SDL_SCANCODE_TAB;
    m_jump = m_jump || event.key.scancode == SDL_SCANCODE_SPACE;
    m_confirm = m_confirm || event.key.scancode == SDL_SCANCODE_RETURN || event.key.scancode == SDL_SCANCODE_KP_ENTER;
    m_attack = m_attack || event.key.scancode == SDL_SCANCODE_E;
    break;
  case SDL_EVENT_KEY_UP:
    if (event.key.scancode < SDL_SCANCODE_COUNT)
      m_held.reset(event.key.scancode);
    break;
  case SDL_EVENT_MOUSE_MOTION:
    if (m_hasMouse || event.motion.state != 0) {
      m_mouseRight += event.motion.xrel * kDegrees;
      m_mouseUp -= event.motion.yrel * kDegrees;
    }
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    CatchMouse(true);
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    m_wheel += event.wheel.y;
    break;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    m_held.reset();
    CatchMouse(false);
    break;
  default:
    break;
  }
}

void CameraInput::Rumble(bool isOn) {
  if (std::exchange(m_rumbles, isOn) != isOn)
    PADControlMotor(0, isOn ? PAD_MOTOR_RUMBLE : PAD_MOTOR_STOP_HARD);
}

CameraControls CameraInput::Read() {
  const auto keys = [&](SDL_Scancode more, SDL_Scancode less) {
    return static_cast<float>(m_held[more]) - static_cast<float>(m_held[less]);
  };
  CameraControls controls;
  controls.forward = keys(SDL_SCANCODE_W, SDL_SCANCODE_S);
  controls.right = keys(SDL_SCANCODE_D, SDL_SCANCODE_A);
  controls.up = keys(SDL_SCANCODE_E, SDL_SCANCODE_Q);
  controls.turnRight = keys(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT);
  controls.turnUp = keys(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN);
  controls.fast = m_held[SDL_SCANCODE_LSHIFT] || m_held[SDL_SCANCODE_RSHIFT];
  controls.degreesRight = m_mouseRight;
  controls.degreesUp = m_mouseUp;
  controls.speedSteps = m_wheel;
  controls.reset = m_reset;
  controls.changeWalls = m_walls;
  controls.changeView = m_view;
  controls.look = m_look;
  controls.changePlaying = m_playing;
  controls.changeTimes = m_times;
  controls.jump = m_jump;
  controls.jumpHeld = m_held[SDL_SCANCODE_SPACE];
  controls.crouchHeld = m_held[SDL_SCANCODE_Q]; // Ctrl would clash with shortcuts of macOS
  controls.attack = m_attack;
  controls.claws = m_claws;
  controls.goBehind = m_behind;
  controls.confirm = m_confirm || m_jump;
  controls.attackHeld = m_held[SDL_SCANCODE_E];
  controls.swim = controls.attackHeld ? 1.0f : 0.0f; // one key for both: he cannot attack in the water
  controls.slowly = controls.fast;
  const auto hold = [&](bool isHeld, std::uint32_t button) { controls.menu |= isHeld ? button | MenuButton::kAny : 0; };
  hold(m_held[SDL_SCANCODE_LEFT] || m_held[SDL_SCANCODE_A], MenuButton::kLeft);
  hold(m_held[SDL_SCANCODE_RIGHT] || m_held[SDL_SCANCODE_D], MenuButton::kRight);
  hold(m_held[SDL_SCANCODE_UP] || m_held[SDL_SCANCODE_W], MenuButton::kUp);
  hold(m_held[SDL_SCANCODE_DOWN] || m_held[SDL_SCANCODE_S], MenuButton::kDown);
  hold(m_held[SDL_SCANCODE_RETURN], MenuButton::kA | MenuButton::kStart);
  hold(m_held[SDL_SCANCODE_SPACE], MenuButton::kA);
  hold(m_held[SDL_SCANCODE_ESCAPE] || m_held[SDL_SCANCODE_BACKSPACE], MenuButton::kB | MenuButton::kBack);
  hold(m_held[SDL_SCANCODE_ESCAPE], MenuButton::kPause);
  hold(m_held[SDL_SCANCODE_X], MenuButton::kX);
  hold(m_held[SDL_SCANCODE_Y], MenuButton::kY);
  hold(m_held[SDL_SCANCODE_Q], MenuButton::kL);
  hold(m_held[SDL_SCANCODE_E], MenuButton::kR);
  m_mouseRight = m_mouseUp = m_wheel = 0;
  m_reset = m_walls = m_view = m_playing = m_times = m_jump = m_attack = m_claws = m_look = m_behind = m_confirm = false;

  PADStatus pads[PAD_CHANMAX];
  PADRead(pads);
  PADClampCircle(pads); // leaves out the small movements of a stick at rest
  const PADStatus& pad = pads[0];
  const bool usesPad = pad.button != 0 || pad.stickX != 0 || pad.stickY != 0 || pad.substickX != 0 || pad.substickY != 0;
  if (m_controller.Update(pad.err != PAD_ERR_NO_CONTROLLER, pad.err == PAD_ERR_NONE && usesPad, m_held.any()))
    controls.menu |= MenuButton::kPause;
  unsigned buttons = 0;
  if (pad.err == PAD_ERR_NONE) {
    // The largest numbers that PADClampCircle leaves
    constexpr float kStick = 56, kSubstick = 44, kTrigger = 150;
    const auto add = [](float& control, float value) { control = std::clamp(control + value, -1.0f, 1.0f); };
    add(controls.forward, pad.stickY / kStick);
    add(controls.right, pad.stickX / kStick);
    add(controls.up, (pad.triggerRight - pad.triggerLeft) / kTrigger);
    add(controls.turnRight, pad.substickX / kSubstick);
    add(controls.turnUp, pad.substickY / kSubstick);
    controls.fast = controls.fast || (pad.button & PAD_BUTTON_A) != 0;
    controls.jumpHeld = controls.jumpHeld || (pad.button & PAD_BUTTON_A) != 0;
    controls.crouchHeld = controls.crouchHeld || (pad.button & PAD_TRIGGER_L) != 0 || pad.triggerLeft > kTrigger / 2;
    controls.attackHeld = controls.attackHeld || (pad.button & PAD_BUTTON_B) != 0;
    controls.swim = std::max({controls.swim, std::min(pad.triggerRight / kTrigger, 1.0f), (pad.button & PAD_TRIGGER_R) != 0 ? 1.0f : 0.0f});
    buttons = pad.button;
    const auto press = [&](unsigned button, std::uint32_t menu) { hold((pad.button & button) != 0, menu); };
    press(PAD_BUTTON_LEFT, MenuButton::kLeft);
    press(PAD_BUTTON_RIGHT, MenuButton::kRight);
    press(PAD_BUTTON_UP, MenuButton::kUp);
    press(PAD_BUTTON_DOWN, MenuButton::kDown);
    press(PAD_BUTTON_A, MenuButton::kA);
    press(PAD_BUTTON_B, MenuButton::kB | MenuButton::kBack);
    press(PAD_BUTTON_X, MenuButton::kX);
    press(PAD_BUTTON_Y, MenuButton::kY);
    press(PAD_BUTTON_START, MenuButton::kStart);
    press(PAD_TRIGGER_L, MenuButton::kL);
    press(PAD_TRIGGER_R, MenuButton::kR);
    hold(pad.stickX < -kStick / 2, MenuButton::kStickLeft);
    hold(pad.stickX > kStick / 2, MenuButton::kStickRight);
    hold(pad.stickY > kStick / 2, MenuButton::kStickUp);
    hold(pad.stickY < -kStick / 2, MenuButton::kStickDown);
  }
  const unsigned pressed = buttons & ~m_buttons;
  m_buttons = buttons;
  controls.reset = controls.reset || (pressed & PAD_BUTTON_Y) != 0;
  controls.changeWalls = controls.changeWalls || (pressed & PAD_BUTTON_B) != 0;
  controls.look = controls.look || (pressed & PAD_BUTTON_X) != 0;
  controls.changePlaying = controls.changePlaying || (pressed & PAD_BUTTON_START) != 0;
  controls.confirm = controls.confirm || (pressed & PAD_BUTTON_START) != 0;
  controls.jump = controls.jump || (pressed & PAD_BUTTON_A) != 0;
  controls.attack = controls.attack || (pressed & PAD_BUTTON_B) != 0;
  controls.claws = controls.claws || (pressed & PAD_TRIGGER_R) != 0;
  controls.goBehind = controls.goBehind || (pressed & PAD_TRIGGER_R) != 0; // the same button in the original, too
  return controls;
}

} // namespace vexxed
