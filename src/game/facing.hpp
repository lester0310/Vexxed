// Objects that turn to where they move, such as manta rays and the airship. CAutoSpin in AutoSpin.cpp
#pragma once

#include <algorithm>
#include <cmath>

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

namespace vexxed {

// Angles in degrees. Balls that roll over the ground (the kind 2) are in kicked_balls.hpp.
struct FacingSettings {
  float yawSpeed = 0; // SpinAY: a second
  float pitchSpeed = 0, mostPitch = 0; // SpinAX and SpinAXL: its nose goes up and down; a limit of 0 is none
  float rollSpeed = 0, mostRoll = 0; // SpinAZ and SpinAZL: it leans into curves
  float rollPerYaw = 0; // SpinAZF: how far, for each degree a second of the curve
  int pitchKind = 0, rollKind = 0; // SpinAXT and SpinAZT

  // actor_variables, first of the type and then of the object
  void Apply(const TextPart& settings) {
    for (const TextPart& part : settings.parts) {
      if (part.name.rfind("spina", 0) != 0)
        continue;
      const double number = part.Number();
      const float value = std::isfinite(number) ? static_cast<float>(std::clamp(number, -1e6, 1e6)) : 0.0f;
      if (part.name == "spinay")
        yawSpeed = value;
      else if (part.name == "spinax")
        pitchSpeed = value;
      else if (part.name == "spinaxl")
        mostPitch = value;
      else if (part.name == "spinaxt")
        pitchKind = static_cast<int>(value);
      else if (part.name == "spinaz")
        rollSpeed = value;
      else if (part.name == "spinazl")
        mostRoll = value;
      else if (part.name == "spinazf")
        rollPerYaw = value;
      else if (part.name == "spinazt")
        rollKind = static_cast<int>(value);
    }
  }
  bool Pitches() const { return pitchKind == 1 && pitchSpeed != 0; }
  bool Leans() const { return rollKind == 1 && rollSpeed != 0; }
  bool IsOn() const { return yawSpeed != 0 || Pitches() || Leans(); }

  // How far it turns around each axis in this time. One after the other: the lean needs the new yaw.
  float Yaw(const Vector& movement, float yaw, float seconds) const {
    constexpr float kSlowest = 0.06f; // metres a second; the original: 1 mm in a frame
    if (yawSpeed == 0 || std::hypot(movement[0], movement[2]) < kSlowest * seconds)
      return 0;
    const float away = std::remainder(std::atan2(movement[0], movement[2]) * kDegrees + 180 - yaw, 360.0f);
    const float part = std::min(std::fabs(away) / kNear, 1.0f); // slower when it is almost there
    return Towards(away, yawSpeed * part * part * seconds);
  }
  float Pitch(const Vector& movement, float pitch, float seconds) const {
    if (!Pitches() || std::fabs(movement[1]) < 1e-6f)
      return 0;
    const float wanted = std::atan2(movement[1], std::hypot(movement[0], movement[2])) * kDegrees;
    return Towards(std::remainder((mostPitch != 0 ? std::clamp(wanted, -mostPitch, mostPitch) : wanted) - pitch, 360.0f), pitchSpeed * seconds);
  }
  // `yawed`: how far it turned since the last time
  float Roll(float yawed, float roll, float seconds) const {
    if (!Leans() || seconds < 0.001f)
      return 0;
    constexpr float kUsualMost = 170, kSlower = 0.3f;
    const float most = mostRoll != 0 ? mostRoll : kUsualMost;
    const float away = std::clamp(yawed / seconds * rollPerYaw, -most, most) - std::remainder(roll, 360.0f);
    return Towards(away, rollSpeed * (std::fabs(away) <= kNear ? kSlower : 1) * seconds);
  }

private:
  static constexpr float kDegrees = 57.2957795f, kNear = 10;
  static float Towards(float away, float most) { return std::clamp(away, -std::fabs(most), std::fabs(most)); }
};

} // namespace vexxed
