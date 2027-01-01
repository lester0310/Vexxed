#include "camera_input.hpp"

#include "menu/action_buttons.hpp"
#include "video/picture.hpp"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_haptic.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_touch.h>
#include <SDL3/SDL_video.h>
#include <aurora/aurora.h>
#include <dolphin/pad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

SDL_Scancode ToScancode(KeyCode code) {
  const int number = KeyNumber(code);
  return number > 0 ? static_cast<SDL_Scancode>(number) : SDL_SCANCODE_UNKNOWN; // a mouse button has none
}

// Whether the settings have taken the event, to make it the key of an action
bool TakeForSettings(const SDL_Event& event) {
  if (!keyCapture.isWaiting || keyCapture.pressed || keyCapture.isCancelled)
    return false;
  if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    keyCapture.pressed = KeyOfNumber(-static_cast<int>(event.button.button));
    return true;
  }
  if (event.type != SDL_EVENT_KEY_DOWN)
    return false;
  if (event.key.repeat || (event.key.mod & SDL_KMOD_GUI) != 0)
    return true;
  const int number = static_cast<int>(event.key.scancode);
  if (event.key.scancode == SDL_SCANCODE_ESCAPE)
    keyCapture.isCancelled = true;
  else if (const auto key = KeyOfNumber(number); key && !IsKeptByTheGame(number))
    keyCapture.pressed = key;
  else
    keyCapture.isRefused = true;
  return true;
}

// Aurora gives the buttons of some controllers another order, see default_pad_bindings in its input/legacy.cpp.
ControllerButtons ButtonsOf(int port, bool isModern) {
  constexpr std::array kPlaces{SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST};
  constexpr std::uint8_t kRight = 1, kLeft = 3;
  ControllerButtons out;
  const auto channel = static_cast<u32>(port);
  const PADControllerType type = PADGetControllerType(channel);
  const bool isLikeGameCube = type == PAD_TYPE_XBOX360 || type == PAD_TYPE_XBOXONE || type == PAD_TYPE_GAMECUBE || type == PAD_TYPE_NSO_GAMECUBE;
  out.answers[1] = isLikeGameCube ? kRight : kLeft; // X
  out.answers[3] = isLikeGameCube ? kLeft : kRight; // B
  out.attack = out.answers[isModern ? 1 : 3];
  const s32 index = PADGetIndexForPort(channel);
  SDL_Gamepad* const pad = index >= 0 ? PADGetSDLGamepadForIndex(static_cast<u32>(index)) : nullptr;
  using Label = ControllerButtons::Label;
  for (std::size_t i = 0; pad && i < kPlaces.size(); ++i)
    switch (SDL_GetGamepadButtonLabel(pad, kPlaces[i])) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: out.labels[i] = Label::A; break;
    case SDL_GAMEPAD_BUTTON_LABEL_B: out.labels[i] = Label::B; break;
    case SDL_GAMEPAD_BUTTON_LABEL_X: out.labels[i] = Label::X; break;
    case SDL_GAMEPAD_BUTTON_LABEL_Y: out.labels[i] = Label::Y; break;
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: out.labels[i] = Label::Cross; break;
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: out.labels[i] = Label::Circle; break;
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: out.labels[i] = Label::Square; break;
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: out.labels[i] = Label::Triangle; break;
    default: break;
    }
  return out;
}

} // namespace

bool CameraInput::IsHeld(KeyCode code) const {
  if (code == KeyCode::MouseLeft)
    return m_mouseLeftHeld;
  if (code == KeyCode::MouseRight)
    return m_mouseRightHeld;
  const SDL_Scancode sc = ToScancode(code);
  return sc != SDL_SCANCODE_UNKNOWN && m_held[sc];
}

bool CameraInput::MatchesKey(KeyCode code, SDL_Scancode scancode) const {
  const SDL_Scancode sc = ToScancode(code);
  return sc != SDL_SCANCODE_UNKNOWN && sc == scancode;
}

bool CameraInput::MatchesMouse(KeyCode code, std::uint8_t button) const { return KeyNumber(code) == -static_cast<int>(button); }

// With Command, Control or Alt, a key is a command for the computer, unless one of these two is the key of an action.
bool CameraInput::IsShortcut(const SDL_KeyboardEvent& key) const {
  unsigned modifiers = SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT;
  for (const KeyCode code : {m_settings.keyJump, m_settings.keyAttack, m_settings.keyCrouch, m_settings.keyClaws, m_settings.keyLook,
                             m_settings.keyBehind, m_settings.keyReset, m_settings.keyFly}) {
    const SDL_Scancode bound = ToScancode(code);
    if (bound == SDL_SCANCODE_LCTRL || bound == SDL_SCANCODE_RCTRL)
      modifiers &= ~static_cast<unsigned>(SDL_KMOD_CTRL);
    if (bound == SDL_SCANCODE_LALT || bound == SDL_SCANCODE_RALT)
      modifiers &= ~static_cast<unsigned>(SDL_KMOD_ALT);
  }
  return (key.mod & modifiers) != 0;
}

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
         "              N toggles fly mode (when cheat is on), P fly through the level with the camera, or play again, V show the solid surfaces, F frame times,\n"
         "              J gives Vexx the model of the movies, or his usual one, ` or F3 where he stands\n"
         "  Mouse       turns the camera; Escape frees the pointer, a click into the window catches it again\n"
         "  Controller  GameCube: left stick moves, A jumps, B attacks, L crouches/dives, R swims/claws/behind, X looks, Y resets, Start pauses/plays\n"
         "              Modern:   left stick moves, A jumps, X attacks, B/L crouches/dives, R swims/claws/behind, Y looks, Z resets, L+R fly mode (cheat), Start pauses/plays\n";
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

void CameraInput::Handle(const SDL_Event& given) {
  constexpr float kDegrees = 0.2f; // for each point that the mouse moves
  SDL_Event event = given;
  if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) && event.key.scancode == SDL_SCANCODE_AC_BACK) { // the Back button of Android
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    event.key.key = SDLK_ESCAPE;
  } else if (event.type == SDL_EVENT_KEY_DOWN) {
    touch.Hide(); // a keyboard, or a remote control
  }
  if (TakeForSettings(event))
    return; // it is not held either, or it would act in the menu at once
  switch (event.type) {
  case SDL_EVENT_KEY_DOWN:
    if (event.key.repeat || IsShortcut(event.key) || event.key.scancode >= SDL_SCANCODE_COUNT)
      break;
    if (event.key.scancode == SDL_SCANCODE_ESCAPE)
      CatchMouse(false);
    m_held.set(event.key.scancode);
    m_tapped.set(event.key.scancode);
    m_reset = m_reset || MatchesKey(m_settings.keyReset, event.key.scancode);
    m_walls = m_walls || event.key.scancode == SDL_SCANCODE_C;
    m_view = m_view || event.key.scancode == SDL_SCANCODE_V;
    m_playing = m_playing || event.key.scancode == SDL_SCANCODE_P;
    m_times = m_times || event.key.scancode == SDL_SCANCODE_F;
    m_look = m_look || MatchesKey(m_settings.keyLook, event.key.scancode);
    m_claws = m_claws || MatchesKey(m_settings.keyClaws, event.key.scancode);
    m_behind = m_behind || MatchesKey(m_settings.keyBehind, event.key.scancode);
    m_jump = m_jump || MatchesKey(m_settings.keyJump, event.key.scancode);
    m_confirm = m_confirm || event.key.scancode == SDL_SCANCODE_RETURN || event.key.scancode == SDL_SCANCODE_KP_ENTER;
    m_attack = m_attack || MatchesKey(m_settings.keyAttack, event.key.scancode);
    m_flyToggle = m_flyToggle || MatchesKey(m_settings.keyFly, event.key.scancode);
    m_changeModel = m_changeModel || event.key.scancode == SDL_SCANCODE_J;
    m_toggleFullscreen = m_toggleFullscreen || event.key.scancode == SDL_SCANCODE_F10;
    if (!event.key.repeat && (event.key.scancode == SDL_SCANCODE_GRAVE || event.key.scancode == SDL_SCANCODE_NONUSBACKSLASH || event.key.scancode == SDL_SCANCODE_F3))
      m_showsPosition = !m_showsPosition;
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
    if (event.button.button == SDL_BUTTON_LEFT)
      m_mouseLeftHeld = true;
    else if (event.button.button == SDL_BUTTON_RIGHT)
      m_mouseRightHeld = true;
    if (m_hasMouse) {
      m_reset = m_reset || MatchesMouse(m_settings.keyReset, event.button.button);
      m_look = m_look || MatchesMouse(m_settings.keyLook, event.button.button);
      m_claws = m_claws || MatchesMouse(m_settings.keyClaws, event.button.button);
      m_behind = m_behind || MatchesMouse(m_settings.keyBehind, event.button.button);
      m_jump = m_jump || MatchesMouse(m_settings.keyJump, event.button.button);
      m_attack = m_attack || MatchesMouse(m_settings.keyAttack, event.button.button);
      m_flyToggle = m_flyToggle || MatchesMouse(m_settings.keyFly, event.button.button);
    }
    CatchMouse(true);
    break;
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (event.button.button == SDL_BUTTON_LEFT)
      m_mouseLeftHeld = false;
    else if (event.button.button == SDL_BUTTON_RIGHT)
      m_mouseRightHeld = false;
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    m_wheel += event.wheel.y;
    break;
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED:
    HandleFinger(event.tfinger);
    break;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    touch.LetGo();
    m_held.reset();
    m_tapped.reset();
    m_mouseLeftHeld = m_mouseRightHeld = false;
    CatchMouse(false);
    break;
  default:
    break;
  }
}

void CameraInput::Rumble(bool isOn) {
  const bool wanted = isOn && m_settings.controllerRumble;
  if (std::exchange(m_rumbles, wanted) != wanted)
    PADControlMotor(m_padChannel, wanted ? PAD_MOTOR_RUMBLE : PAD_MOTOR_STOP_HARD);
}

void CameraInput::ShowTouch() {
  int count = 0;
  SDL_TouchID* const devices = SDL_GetTouchDevices(&count);
  for (int i = 0; devices && i < count; ++i)
    hasTouchscreen = hasTouchscreen || SDL_GetTouchDeviceType(devices[i]) == SDL_TOUCH_DEVICE_DIRECT;
  SDL_free(devices);
  if (hasTouchscreen)
    touch.Show();
}

void CameraInput::HandleFinger(const SDL_TouchFingerEvent& event) {
  if (SDL_GetTouchDeviceType(event.touchID) != SDL_TOUCH_DEVICE_DIRECT)
    return; // the touchpad of a computer
  hasTouchscreen = true;
  const Rectangle window = WindowOnScreen();
  const float x = std::lerp(window.left, window.right, event.x), y = std::lerp(window.top, window.bottom, event.y);
  if (event.type == SDL_EVENT_FINGER_DOWN)
    touch.Down(event.fingerID, x, y);
  else if (event.type == SDL_EVENT_FINGER_MOTION)
    touch.Move(event.fingerID, x, y);
  else if (event.type == SDL_EVENT_FINGER_CANCELED)
    touch.Cancel(event.fingerID);
  else
    touch.Up(event.fingerID);
}

void CameraInput::ReadTouch(CameraControls& controls, bool usesPad) {
  const Rectangle window = WindowOnScreen();
  TouchControls::Area safe{window.left, window.top, window.right, window.bottom};
  SDL_Rect part{};
  int width = 0, height = 0;
  if (SDL_GetWindowSafeArea(aurora_get_window(), &part) && SDL_GetWindowSize(aurora_get_window(), &width, &height) && width > 0 && height > 0) {
    const auto across = [&](int at) { return std::lerp(window.left, window.right, static_cast<float>(at) / static_cast<float>(width)); };
    const auto down = [&](int at) { return std::lerp(window.top, window.bottom, static_cast<float>(at) / static_cast<float>(height)); };
    safe = {across(part.x), down(part.y), across(part.x + part.w), down(part.y + part.h)};
  }
  // Nothing can be drawn on the bars around the picture.
  safe = {std::max(safe.left, -SideWidth()), std::max(safe.top, 0.0f), std::min(safe.right, kScreenWidth + SideWidth()), std::min(safe.bottom, kScreenHeight)};
  touch.SetArea({window.left, window.top, window.right, window.bottom}, safe);
#ifdef __ANDROID__
  // The buttons are made for a thumb, not for a part of the screen: on a tablet they would be twice as large as on a phone. Android
  // says how many pixels are in an inch, roughly: 160 times the scale of the display.
  constexpr float kPhoneHeight = 67; // millimetres, for which the places of the buttons are made
  int pixelsHigh = 0;
  float fit = 1;
  if (const float scale = SDL_GetWindowDisplayScale(aurora_get_window()); scale > 0 && SDL_GetWindowSizeInPixels(aurora_get_window(), nullptr, &pixelsHigh) && pixelsHigh > 0)
    fit = std::clamp(kPhoneHeight / (static_cast<float>(pixelsHigh) / (scale * 160) * 25.4f), 0.55f, 1.0f);
  touch.SetSize(fit * static_cast<float>(m_settings.touchSize) / 100);
#else
  touch.SetSize(static_cast<float>(m_settings.touchSize) / 100); // only the phone style uses it
#endif
  touch.SetOpacity(static_cast<float>(m_settings.touchOpacity) / 100);
  touch.SetUse(m_settings.touchButtons == 1 ? TouchControls::Use::Always
               : m_settings.touchButtons == 2 && m_hasPad ? TouchControls::Use::Never : TouchControls::Use::Automatic);
  if (usesPad)
    touch.Hide();
  touch.AddTo(controls, m_settings);
  if (const auto buzz = touch.TakeBuzz(); buzz && m_settings.touchVibration)
    ShakePhone(buzz->strength, buzz->milliseconds);
}

// The motor of the phone itself. SDL lists it among the things that can shake, with this name, beside the controllers.
void CameraInput::ShakePhone(float strength, int milliseconds) {
  if (!std::exchange(m_lookedForMotor, true)) {
    int count = 0;
    SDL_HapticID* const all = SDL_GetHaptics(&count);
    for (int i = 0; all && i < count && !m_phoneMotor; ++i)
      if (const char* const name = SDL_GetHapticNameForID(all[i]); name && std::string_view(name) == "VIBRATOR_SERVICE")
        m_phoneMotor = SDL_OpenHaptic(all[i]);
    SDL_free(all);
    if (m_phoneMotor && !SDL_InitHapticRumble(m_phoneMotor)) {
      SDL_CloseHaptic(m_phoneMotor);
      m_phoneMotor = nullptr;
    }
  }
  if (m_phoneMotor)
    SDL_PlayHapticRumble(m_phoneMotor, strength, static_cast<Uint32>(milliseconds));
}

void CameraInput::AddTouch(CameraControls& controls) {
  touch.SetStyle(TouchControls::Style::Phone);
  touch.Show();
  ReadTouch(controls, false);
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
  const float mouseSpeed = static_cast<float>(m_settings.mouseSensitivity) / 100.0f;
  controls.degreesRight = m_mouseRight * mouseSpeed * (m_settings.invertMouseX ? -1.0f : 1.0f);
  controls.degreesUp = m_mouseUp * mouseSpeed * (m_settings.invertMouseY ? -1.0f : 1.0f);
  controls.speedSteps = m_wheel;
  controls.reset = m_reset;
  controls.changeWalls = m_walls;
  controls.changeView = m_view;
  controls.look = m_look;
  controls.changePlaying = m_playing;
  controls.changeTimes = m_times;
  controls.jump = m_jump;
  controls.jumpHeld = IsHeld(m_settings.keyJump);
  controls.crouchHeld = IsHeld(m_settings.keyCrouch);
  controls.attack = m_attack;
  controls.claws = m_claws;
  controls.goBehind = m_behind;
  controls.flyToggle = m_flyToggle;
  controls.flyUp = static_cast<float>(IsHeld(m_settings.keyJump)) - static_cast<float>(IsHeld(m_settings.keyCrouch));
  controls.flyFast = controls.fast || IsHeld(m_settings.keyAttack);
  controls.flyByAxes = m_held[SDL_SCANCODE_C];
  controls.changeModel = m_changeModel;
  controls.toggleFullscreen = m_toggleFullscreen;
  controls.confirm = m_confirm || m_jump;
  controls.attackHeld = IsHeld(m_settings.keyAttack);
  controls.swim = controls.attackHeld ? 1.0f : 0.0f; // one key for both: he cannot attack in the water
  controls.slowly = controls.fast;
  const auto hold = [&](bool isHeld, std::uint32_t button) { controls.menu |= isHeld ? button | MenuButton::kAny : 0; };
  const auto keysNow = m_held | m_tapped;
  hold(keysNow[SDL_SCANCODE_LEFT] || keysNow[SDL_SCANCODE_A], MenuButton::kLeft);
  hold(keysNow[SDL_SCANCODE_RIGHT] || keysNow[SDL_SCANCODE_D], MenuButton::kRight);
  hold(keysNow[SDL_SCANCODE_UP] || keysNow[SDL_SCANCODE_W], MenuButton::kUp);
  hold(keysNow[SDL_SCANCODE_DOWN] || keysNow[SDL_SCANCODE_S], MenuButton::kDown);
  hold(keysNow[SDL_SCANCODE_RETURN], MenuButton::kA | MenuButton::kStart);
  hold(keysNow[SDL_SCANCODE_SPACE], MenuButton::kA);
  hold(keysNow[SDL_SCANCODE_ESCAPE] || keysNow[SDL_SCANCODE_BACKSPACE], MenuButton::kB | MenuButton::kBack);
  hold(keysNow[SDL_SCANCODE_ESCAPE], MenuButton::kPause);
  hold(keysNow[SDL_SCANCODE_X], MenuButton::kX);
  hold(keysNow[SDL_SCANCODE_Y], MenuButton::kY);
  hold(keysNow[SDL_SCANCODE_Q], MenuButton::kL);
  hold(keysNow[SDL_SCANCODE_E], MenuButton::kR);
  m_mouseRight = m_mouseUp = m_wheel = 0;
  m_reset = m_walls = m_view = m_playing = m_times = m_jump = m_attack = m_claws = m_look = m_behind = m_confirm = m_flyToggle = m_changeModel = m_toggleFullscreen = false;
  m_tapped.reset();

  PADStatus pads[PAD_CHANMAX];
  PADRead(pads);
  PADClampCircle(pads); // leaves out the small movements of a stick at rest
  int activeChannel = -1;
  for (int i = 0; i < PAD_CHANMAX; ++i) {
    if (pads[i].err == PAD_ERR_NONE) {
      activeChannel = i;
      break;
    }
  }
  const bool hasPad = activeChannel >= 0;
  if (hasPad && !m_hasPad)
    touch.Hide(); // the player has just taken it. A finger brings the buttons back.
  m_hasPad = isControllerConnected = hasPad;
  bool usesPad = false;
  if (hasPad) {
    const PADStatus& p = pads[activeChannel];
    usesPad = p.button != 0 || p.stickX != 0 || p.stickY != 0 || p.substickX != 0 || p.substickY != 0;
  }
  if (m_controller.Update(hasPad, hasPad && usesPad, m_held.any())) {
    controls.menu |= MenuButton::kPause;
    controls.controllerUnplugged = true;
  }
  unsigned buttons = 0;
  bool lrNow = false;
  controllerButtons.reset();
  if (activeChannel >= 0) {
    controllerButtons = ButtonsOf(activeChannel, m_settings.controllerLayout == 1);
    if (activeChannel != m_padChannel) {
      if (m_rumbles) {
        PADControlMotor(m_padChannel, PAD_MOTOR_STOP_HARD);
        PADControlMotor(activeChannel, PAD_MOTOR_RUMBLE);
      }
      m_padChannel = activeChannel;
    }
    const PADStatus& pad = pads[activeChannel];
    // The largest numbers that PADClampCircle leaves
    constexpr float kStick = 56, kSubstick = 44, kTrigger = 150;
    const auto add = [](float& control, float value) { control = std::clamp(control + value, -1.0f, 1.0f); };
    const float lx = RescaleStickAxis(pad.stickX, kStick, m_settings.stickDeadzone);
    const float ly = RescaleStickAxis(pad.stickY, kStick, m_settings.stickDeadzone);
    const float rx = RescaleStickAxis(pad.substickX, kSubstick, m_settings.stickDeadzone);
    const float ry = RescaleStickAxis(pad.substickY, kSubstick, m_settings.stickDeadzone);
    add(controls.forward, ly);
    add(controls.right, lx);
    add(controls.up, (pad.triggerRight - pad.triggerLeft) / kTrigger);
    const float stickSpeed = static_cast<float>(m_settings.cameraSensitivity) / 100.0f;
    controls.turnRight = std::clamp(controls.turnRight + rx * stickSpeed * (m_settings.invertCameraX ? -1.0f : 1.0f), -2.0f, 2.0f);
    controls.turnUp = std::clamp(controls.turnUp + ry * stickSpeed * (m_settings.invertCameraY ? -1.0f : 1.0f), -2.0f, 2.0f);
    const bool modern = m_settings.controllerLayout == 1;
    const unsigned attackBtn = modern ? PAD_BUTTON_X : PAD_BUTTON_B;
    const bool crouchBtn = (pad.button & PAD_TRIGGER_L) != 0 || pad.triggerLeft > kTrigger * 0.08f || (modern && (pad.button & PAD_BUTTON_B) != 0);
    controls.fast = controls.fast || (pad.button & PAD_BUTTON_A) != 0;
    controls.jumpHeld = controls.jumpHeld || (pad.button & PAD_BUTTON_A) != 0;
    controls.crouchHeld = controls.crouchHeld || crouchBtn;
    controls.attackHeld = controls.attackHeld || (pad.button & attackBtn) != 0;
    controls.swim = std::max({controls.swim, std::min(pad.triggerRight / kTrigger, 1.0f), (pad.button & PAD_TRIGGER_R) != 0 ? 1.0f : 0.0f});
    const bool isLeft = (pad.button & PAD_TRIGGER_L) != 0 || pad.triggerLeft > kTrigger * 0.08f, isRight = (pad.button & PAD_TRIGGER_R) != 0 || pad.triggerRight > kTrigger * 0.08f;
    lrNow = isLeft && isRight;
    if (isLeft || isRight) // s_actions 5 and 6: with both, up counts
      controls.flyUp = isRight ? 1.0f : -1.0f;
    controls.flyFast = controls.flyFast || (pad.button & attackBtn) != 0;
    controls.flyByAxes = controls.flyByAxes || (pad.button & PAD_BUTTON_A) != 0;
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
    hold(lx < -0.5f, MenuButton::kStickLeft);
    hold(lx > 0.5f, MenuButton::kStickRight);
    hold(ly > 0.5f, MenuButton::kStickUp);
    hold(ly < -0.5f, MenuButton::kStickDown);
  }
  const unsigned pressed = buttons & ~m_buttons;
  m_buttons = buttons;
  const bool modern = m_settings.controllerLayout == 1;
  controls.reset = controls.reset || (pressed & (modern ? PAD_TRIGGER_Z : PAD_BUTTON_Y)) != 0;
  controls.changeWalls = controls.changeWalls || (pressed & PAD_BUTTON_B) != 0;
  controls.look = controls.look || (pressed & (modern ? PAD_BUTTON_Y : PAD_BUTTON_X)) != 0;
  controls.changePlaying = controls.changePlaying || (pressed & PAD_BUTTON_START) != 0;
  controls.confirm = controls.confirm || (pressed & PAD_BUTTON_START) != 0;
  controls.jump = controls.jump || (pressed & PAD_BUTTON_A) != 0;
  controls.attack = controls.attack || (pressed & (modern ? PAD_BUTTON_X : PAD_BUTTON_B)) != 0;
  controls.claws = controls.claws || (pressed & PAD_TRIGGER_R) != 0;
  controls.goBehind = controls.goBehind || (pressed & PAD_TRIGGER_R) != 0; // the same button in the original, too
  if (lrNow && !m_lrHeld)
    controls.flyToggle = true;
  m_lrHeld = lrNow;
  ReadTouch(controls, usesPad);
  return controls;
}

} // namespace vexxed
