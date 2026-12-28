// Controller and camera preferences for the port, stored beside GraphicsSettings in settings.txt. Without graphics.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

// Portable key identifiers for remappable PC bindings (mapped to SDL scancodes/mouse buttons in input/camera_input.cpp).
enum class KeyCode : int {
  Space = 0, E, Q, G, Z, Tab, R, N, F, C, X, V, B, T, J, K, L, LShift, LCtrl, Enter, Backspace, MouseLeft, MouseRight, Count
};

std::string_view KeyName(KeyCode code);
std::optional<KeyCode> ParseKeyCode(std::string_view name);

struct ControlSettings {
  int cameraSensitivity = 100; // percent (50 to 200)
  bool invertCameraX = false;
  bool invertCameraY = false;
  int stickDeadzone = 15;      // percent of full stick travel (5 to 40)
  bool controllerRumble = true;
  int controllerLayout = 0;    // 0: GameCube, 1: Modern (A jump, X attack, B/L crouch, R claws/behind)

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
