// Controller and camera preferences for the port, stored beside GraphicsSettings in settings.txt. Without graphics.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

// A key or mouse button that an action can have. The named ones are the defaults; the others are numbers behind them, see the table
// in control_settings.cpp.
enum class KeyCode : int { Space = 0, E, Q, G, Z, Tab, R, N, F, C, X, V, B, T, J, K, L, LShift, LCtrl, Enter, Backspace, MouseLeft, MouseRight };

std::string_view KeyName(KeyCode code);
std::optional<KeyCode> ParseKeyCode(std::string_view name);
// The number of the key on a USB keyboard, which is also SDL's scancode. A mouse button: less than 0, minus SDL's number of it.
int KeyNumber(KeyCode code);
std::optional<KeyCode> KeyOfNumber(int number);
// The keys that move Vexx and the camera, and those that always do something else
bool IsKeptByTheGame(int number);

// While the settings ask for a new key, the input gives them the next one instead of doing what it usually does.
struct KeyCapture {
  bool isWaiting = false;
  bool isCancelled = false, isRefused = false; // Escape; a key that the game keeps
  std::optional<KeyCode> pressed;
};
inline KeyCapture keyCapture;

// The settings of a phone leave out what only a computer has: the keys. Those of controllers are there while one is connected.
#ifdef __ANDROID__
inline bool isOnComputer = false;
#else
inline bool isOnComputer = true;
#endif
inline bool isControllerConnected = false; // The input knows it, too.
inline bool usesTouch = false; // Fingers play now, not a controller or a keyboard, so the texts of the settings name no keys.
// Whether the texts of the settings name the keys of the keyboard. Else they name the buttons of a controller, which those for fingers copy.
inline bool NamesKeys() { return !isControllerConnected && !usesTouch; }
inline bool hasTouchscreen = false; // The input knows it. Only then is there a setting for its buttons.
// The buttons are those of the Android app (TouchControls::Style::Phone), so the settings show the rows for them.
#ifdef __ANDROID__
inline bool hasPhoneButtons = true;
#else
inline bool hasPhoneButtons = false;
#endif

struct ControlSettings {
  // The camera with the stick of a controller, or with a finger
  int cameraSensitivity = 100; // percent (50 to 200)
  bool invertCameraX = false;
  bool invertCameraY = false;
  // And with the mouse. A file from before they were there has one value for both, which Parse gives the mouse, too.
  int mouseSensitivity = 100;
  bool invertMouseX = false;
  bool invertMouseY = false;
  int stickDeadzone = 15;      // percent of full stick travel (5 to 40)
  bool controllerRumble = true;
  int controllerLayout = 0;    // 0: Consoles, 1: Modern (A jump, X attack, B/L crouch, R claws/behind)
  int touchButtons = 0;        // 0: until a controller is used, 1: always, 2: never while a controller is connected
  // Of the buttons for playing Vexx in the Android app: per cent of their usual size, and of how strongly they cover the game
  int touchSize = 100, touchOpacity = 100;
  bool touchVibration = true; // the phone shakes a little when a button is pressed, more for a flick and when the claws light

  // Remappable keyboard / mouse action bindings
  KeyCode keyJump = KeyCode::Space;
  KeyCode keyAttack = KeyCode::E;
  KeyCode keyCrouch = KeyCode::Q;
  KeyCode keyClaws = KeyCode::G;
  KeyCode keyLook = KeyCode::Z;
  KeyCode keyBehind = KeyCode::Tab;
  KeyCode keyReset = KeyCode::R;
  KeyCode keyFly = KeyCode::N;

  bool operator==(const ControlSettings&) const = default;

  static ControlSettings Parse(std::string_view text);
  std::string ToText() const;
};

constexpr std::array kLayoutChoices{0, 1};

// Maps a raw stick value in [-maxValue, maxValue] with a circular/axial deadzone percentage into [-1, 1].
// Values inside the deadzone become 0; values outside ramp smoothly from 0 to 1.
float RescaleStickAxis(float raw, float maxValue, int deadzonePercent);

} // namespace vexxed
