// The numbers that decide how Vexx moves, and his animations. Both are in the game's own settings of him,
// data\actors\jinx\jinx.atr.
#pragma once

#include "files/compiled_text.hpp"
#include "files/expression_names.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

enum class Clip {
  Idle, Sneak, Walk, Jog, Run, Skid, Crouch, CrouchedSkid, Jump, DoubleJump, LongJump, HighJump, JumpSlowing,
  WallGrab, WallJump, LedgeCatch, LedgeHang, ShimmyLeft, ShimmyRight, PullUp, Fall, Panic, LandLight, LandHard, LandSplat, Slide, Count
};
inline constexpr std::size_t kClips = static_cast<std::size_t>(Clip::Count);

// How he moves at a ledge. The game has no numbers for it: his animations decide. All values are at equal times from the
// beginning to the end of the animation. The numbers here are only roughly like those of the game: SetLedgeMoves in
// vexx_animator.hpp takes the real ones from the animations.
struct LedgeMoves {
  std::vector<float> pullUp = {0, 1.3f}; // how much higher he is
  // How far the left and the right hand are to the right of his middle
  using Hands = std::vector<std::array<float, 2>>;
  Hands left = {{-0.25f, 0.2f}, {-0.1f, 0.3f}, {-0.3f, 0.55f}, {-0.55f, 0.65f}, {-0.45f, 0.6f}, {-0.4f, 0.25f}, {-0.25f, 0.2f}};
  Hands right = {{-0.2f, 0.25f}, {-0.3f, 0.1f}, {-0.55f, 0.3f}, {-0.65f, 0.55f}, {-0.6f, 0.45f}, {-0.25f, 0.4f}, {-0.2f, 0.25f}};
};

// A sound that belongs to an animation or to something he does. The game calls this a link.
struct VexxSound {
  int number = 0;       // for SoundPlayer
  float time = 0;       // seconds from the start of the animation
  int slot = 0;         // a new sound ends the last one of the same slot, such as his voice, 2. 0: it does not
  bool onGround = false; // it depends on what the ground is made of
  float volume = 1;
};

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
  float wallGrabTime = 0.25f;      // how long he holds on to a wall
  float wallJumpUpSpeed = 12, wallJumpSpeed = 6; // up and away from the wall
  float wallJumpTurnSpeed = 30;
  // He grabs a wall only if he is at least this fast forward, at most this fast up or down, looks at it with not more
  // than this angle, and did not begin to fall longer ago than this.
  float wallGrabMinSpeed = 2, wallGrabMaxUpSpeed = 5, wallGrabMaxAngle = 60, wallGrabFallTime = 0.12f;
  float panicTime = 2, hardLandingTime = 1, splatLandingTime = 2; // of falling
  float slideForce = 0.06f, slideSlopeForce = 0.05f, slideAutoTurn = 0.02f, slideTurn = 0.03f;
  float carvingA = 2, carvingB = 1.8f, braking = 0.95f, slideMostSpeed = 15;

  LedgeMoves ledge;

  std::string model;
  std::optional<BlinkNames> blink;
  struct Animation {
    std::string file;
    float speed = 1;
    float length = 0.5f; // in seconds; whoever loads the file sets this
    std::vector<VexxSound> sounds; // sorted by time
    ExpressionNames expressions;
  };
  std::array<Animation, kClips> clips;
  Animation& Get(Clip clip) { return clips[static_cast<std::size_t>(clip)]; }
  const Animation& Get(Clip clip) const { return clips[static_cast<std::size_t>(clip)]; }

  // Returns nothing, and a message in `error`, if these are not the settings of Vexx.
  static std::optional<VexxSettings> Read(const std::vector<TextPart>& file, std::string& error);
};

} // namespace vexxed
