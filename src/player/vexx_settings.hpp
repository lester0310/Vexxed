// The numbers that decide how Vexx moves, and his animations. Both are in the game's own settings of him,
// data\actors\jinx\jinx.atr.
#pragma once

#include "files/compiled_text.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

enum class Clip {
  Idle, Sneak, Walk, Jog, Run, Skid, Crouch, CrouchedSkid, Jump, DoubleJump, LongJump, HighJump, JumpSlowing,
  Fall, Panic, LandLight, LandHard, LandSplat, Slide, Count
};
inline constexpr std::size_t kClips = static_cast<std::size_t>(Clip::Count);

struct VexxSettings {
  // Units, seconds and degrees. The numbers here are those of the European version.
  float gravity = 2.85f; // times that of the world
  float sneakSpeed = 1.5f, walkSpeed = 3, jogSpeed = 4.5f, runSpeed = 6;
  float turnSpeed = 1000;
  float speedUpTime = 0.65f, slowDownTime = 0.3f; // between standing and running
  float jumpSpeed = 11, doubleJumpSpeed = 13;
  float longJumpSpeed = 11, longJumpUpSpeed = 10; // forward and up
  float highJumpSpeed = 15.5f;     // of the jump while crouching; the original calls it pulse jump
  float lateCrouchTime = 0.1f;     // after a jump begins, crouching still changes it for this long
  float doubleJumpTime = 0.2f;     // after landing, a jump is a double jump for this long
  float releasedJump = 0.875f;     // slows down the way up, 60 times a second, when the button is not held
  float slowingSpeed = 5;          // of a jump that changes to the next animation
  float airControlTime = 0.4f;     // from standing to the top speed
  float earlyJumpTime = 0.1f;      // a jump counts if the button is pressed this long before landing
  float panicTime = 2, hardLandingTime = 1, splatLandingTime = 2; // of falling
  float slideForce = 0.06f, slideSlopeForce = 0.05f, slideAutoTurn = 0.02f, slideTurn = 0.03f;
  float carvingA = 2, carvingB = 1.8f, braking = 0.95f, slideMostSpeed = 15;

  std::string model;
  struct Animation {
    std::string file;
    float speed = 1;
    float length = 0.5f; // in seconds; whoever loads the file sets this
  };
  std::array<Animation, kClips> clips;
  Animation& Get(Clip clip) { return clips[static_cast<std::size_t>(clip)]; }
  const Animation& Get(Clip clip) const { return clips[static_cast<std::size_t>(clip)]; }

  // Returns nothing, and a message in `error`, if these are not the settings of Vexx.
  static std::optional<VexxSettings> Read(const std::vector<TextPart>& file, std::string& error);
};

} // namespace vexxed
