// Controller and camera preferences for the port, stored beside GraphicsSettings in settings.txt. Without graphics.
#pragma once

#include <array>
#include <string>
#include <string_view>

namespace vexxed {

struct ControlSettings {
  int cameraSensitivity = 100; // percent (50 to 200)
  bool invertCameraX = false;
  bool invertCameraY = false;
  int stickDeadzone = 15;      // percent of full stick travel (5 to 40)
  bool controllerRumble = true;
  int controllerLayout = 0;    // 0: GameCube, 1: Modern (A jump, X attack, B/L crouch, R claws/behind)

  bool operator==(const ControlSettings&) const = default;

  static ControlSettings Parse(std::string_view text);
  std::string ToText() const;
};

constexpr std::array kLayoutChoices{0, 1};

// Maps a raw stick value in [-maxValue, maxValue] with a circular/axial deadzone percentage into [-1, 1].
// Values inside the deadzone become 0; values outside ramp smoothly from 0 to 1.
float RescaleStickAxis(float raw, float maxValue, int deadzonePercent);

} // namespace vexxed
