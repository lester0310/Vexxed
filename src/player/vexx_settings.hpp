// The numbers that decide how Vexx moves, and his animations. Both are in the game's own settings of him,
// data\actors\jinx\jinx.atr.
#pragma once

#include "animation/transitions.hpp"
#include "files/compiled_text.hpp"
#include "files/expression_names.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

enum class Clip {
  Idle, Sneak, Walk, Jog, Run, Skid, Crouch, CrouchedSkid, Jump, DoubleJump, LongJump, HighJump, JumpSlowing,
  WallGrab, WallJump, LedgeCatch, LedgeHang, ShimmyLeft, ShimmyRight, PullUp, Fall, Panic, LandLight, LandHard, LandSplat, Slide,
  ClimbIdle, ClimbUp, ClimbLeft, ClimbRight, ClimbSlide, LeapUpStart, LeapUp, LeapUpCatch, LeapLeftStart, LeapLeft, LeapLeftCatch,
  LeapRightStart, LeapRight, LeapRightCatch, BarMove, BarHangLeft, BarHangRight,
  PoleIdleLeft, PoleIdleRight, PoleClimb, PoleDownLeft, PoleDownRight, PoleOnto, PoleLand, PoleSit,
  Slash1, Slash2, Slash3, Charge, ChargeHold, Smash, ChargedSmash, Launch, StabLeft, StabRight, LastStab, ThrowFire, ThrowFireInAir, Ignite, Uppercut, FlareKick, GroundBlast, CancelJump, Dive, DiveLand,
  SurfaceIdle, SurfaceSwim, WaterIdle, WaterSwim, WaterSwimUp, WaterSwimDown, LeapToShore,
  StoneRun, Glide, GlideDive, GlideBrake, Drown,
  Flinch, FlinchBackwards, KnockedBack, KnockedBackLand, GetUp, Dangle, PickedUp, Punched, Shocked, Struggle, BreakFree, Burn, FakeRun, OpenDoors, GateBlast, Finale, SceneCrouch, Balance, BalanceRight, BalanceLeft, LeanLeft, LeanRight, GetOnCannon, SitAtCannon, CannonRecoil, GetGlide, GetStone, GetSwim, BurstLeap, Die, DieSquashed, DieLava, DieQuicksand, DieInAir, LandDead, Celebrate, WallKnockback, SlideLeanLeft, SlideLeanRight, TurnKneeUp, TurnLowerKnee, TurnLeft, TurnRight, WallSneak, WallSneakLeft, WallSneakRight, WallPeekLeft, WallPeekRight, LookOver, LookTurn, Push, CarryIdle, CarryWalk, CarryJump, CarryFall, Lift, Throw, ThrowInAir,
  LookAround, ScratchEar, Startle, LookLeft, LookRight, LookAtClaws, Scout, // when he has stood still for a while
  SlideSkid, // out of a slide
  Count
};
inline constexpr std::size_t kClips = static_cast<std::size_t>(Clip::Count);

// How he moves at a ledge. The game has no numbers for it: his animations decide. All values are at equal times from the
// beginning to the end of the animation. The numbers here are only roughly like those of the game: SetLedgeMoves in
// vexx_animator.hpp takes the real ones from the animations.
struct LedgeMoves {
  std::vector<float> pullUp = {0, 1.3f}; // how much higher he is
  // The same to his right and forward: he leans back first, and ends a step in front of where his hands were.
  std::vector<float> pullUpRight = {0, 0}, pullUpForward = {0, 0};
  // How far the left and the right hand are to the right of his middle
  using Hands = std::vector<std::array<float, 2>>;
  std::vector<float> sneakLeft = {0, 1}, sneakRight = {0, 1}; // with his back to a wall: how far one step takes him
  Hands left = {{-0.25f, 0.2f}, {-0.1f, 0.3f}, {-0.3f, 0.55f}, {-0.55f, 0.65f}, {-0.45f, 0.6f}, {-0.4f, 0.25f}, {-0.25f, 0.2f}};
  Hands right = {{-0.2f, 0.25f}, {-0.3f, 0.1f}, {-0.55f, 0.3f}, {-0.65f, 0.55f}, {-0.6f, 0.45f}, {-0.25f, 0.4f}, {-0.2f, 0.25f}};
};

// How his arms move while he climbs a wall, from the same animations. All places are from the middle of his body, if he
// looks towards smaller z; the first is that of the left arm. Also only roughly like those of the game.
struct ClimbMoves {
  struct Arms {
    std::array<Vector, 2> hands, shoulders;
  };
  static Arms Make(Vector left, Vector right, float height) {
    return {{left, right}, {Vector{-0.13f, height, 0}, Vector{0.13f, height, 0}}};
  }
  std::vector<float> poleOnto = {0, 0.2f, 2.1f, 1.5f, 1.25f, 1.1f, 1.27f}; // how high he is on his way to the top of a pole
  std::vector<Arms> up = {Make({-0.34f, 0.42f, 0}, {0.54f, -0.23f, 0}, 0.2f), Make({-0.1f, -0.53f, 0}, {0.08f, 0.81f, 0}, 0.1f),
                          Make({-0.25f, -0.36f, 0}, {0.28f, 0.65f, 0}, 0.1f), Make({-0.12f, 0.82f, 0}, {0.16f, -0.5f, 0}, 0.1f),
                          Make({-0.34f, 0.42f, 0}, {0.54f, -0.23f, 0}, 0.2f)};
  std::vector<Arms> left = {Make({-0.25f, 0.72f, 0}, {0.19f, 0.7f, 0}, 0.2f), Make({-0.13f, 0.85f, 0}, {0.44f, 0.73f, 0}, 0.35f),
                            Make({-0.56f, 0.75f, 0}, {0.67f, 0.72f, 0}, 0.5f), Make({-0.43f, 0.74f, 0}, {0.49f, 0.75f, 0}, 0.35f),
                            Make({-0.25f, 0.72f, 0}, {0.19f, 0.7f, 0}, 0.2f)};
  std::vector<Arms> right = {Make({-0.19f, 0.72f, 0}, {0.24f, 0.72f, 0}, 0.2f), Make({-0.47f, 0.75f, 0}, {0.15f, 0.86f, 0}, 0.35f),
                             Make({-0.69f, 0.7f, 0}, {0.57f, 0.74f, 0}, 0.5f), Make({-0.5f, 0.75f, 0}, {0.44f, 0.76f, 0}, 0.35f),
                             Make({-0.19f, 0.72f, 0}, {0.24f, 0.72f, 0}, 0.2f)};
};

// How far the animations of his attacks carry him from where they begin: forward, and up. Only roughly like the game's.
struct AttackMoves {
  std::vector<float> slash1 = {0, 0.45f, 0.53f, 0.54f}, slash2 = {0, 0.66f, 0.65f, 0.72f}, slash3 = {0, 0.31f, 0.75f, 0.75f, 0.75f};
  std::vector<float> uppercut = {0, -0.05f, 1.2f, 2.8f, 3.5f, 3.65f, 3.75f};
};

// How far the animation of his leap out of the water carries him. Only roughly like the game's.
struct SwimMoves {
  std::vector<float> leapUp = {0, 1.7f, 2.85f, 3.5f, 3.7f}, leapForward = {0, 0.13f, 0.36f, 0.66f, 1.06f};
};

// A sound that belongs to an animation or to something he does. The game calls this a link.
struct VexxSound {
  int number = 0;       // for SoundPlayer
  float time = 0;       // seconds from the start of the animation
  int slot = 0;         // a new sound ends the last one of the same slot, such as his voice, 2. 0: it does not
  bool onGround = false; // it depends on what the ground is made of
  float volume = 1;
  int ground = 0, groundModifier = 0; // what it takes the ground for, as in SoundPlayer::Options. Only the shadows of the small games have these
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
  float wallGrabTime = 0.25f;      // how long he holds on to a wall
  float wallJumpUpSpeed = 12, wallJumpSpeed = 6; // up and away from the wall
  float wallJumpTurnSpeed = 30;
  // He grabs a wall only if he is at least this fast forward, at most this fast up or down, looks at it with not more
  // than this angle, and did not begin to fall longer ago than this.
  float wallGrabMinSpeed = 2, wallGrabMaxUpSpeed = 5, wallGrabMaxAngle = 60;
  static constexpr float wallGrabFallTime = 0.1f; // jinx.atr asks for 0.12, but the released game does not read that
  float panicTime = 2, hardLandingTime = 1, splatLandingTime = 2; // of falling
  float slideForce = 0.06f, slideSlopeForce = 0.05f, slideAutoTurn = 0.02f, slideTurn = 0.03f;
  float carvingA = 2, carvingB = 1.8f, braking = 0.95f, slideMostSpeed = 15;

  float climbLeapUpSpeed = 10;     // up along a wall; straight up, the game makes it 1.7 times as fast
  float climbLeapSpeed = 10, climbLeapSideUpSpeed = 5; // to the side, and then up

  float poleLeapUpSpeed = 11, poleLeapSpeed = 6;       // from the side of a pole
  float poleTopLeapUpSpeed = 12, poleTopLeapSpeed = 6; // from its top

  float slash1Time = 0.18f, slash2Time = 0.26f, slash3Time = 0.9f, smashTime = 0.32f; // before the next attack can follow
  float slash3Window = 0.45f;      // later than this, the third one is a smash
  float leastCharge = 1, mostCharge = 1.5f; // seconds, for the strong smash
  float stabTimeout = 0.2f;        // seconds without the button that end the stabs
  float stabHold = 0.06f;          // after the animation of each
  int mostStabs = 12;
  float slashTurn = 90;            // before each slash, at most
  float kickSpeed = 18;            // up
  float uppercutCancelSpeed = 5;   // slower than this he can jump out of it
  float cancelJumpSpeed = 8;
  float dashSpeed = 35, dashSpeedUpTime = 0.2f, dashSlowDownTime = 0.1f; // of the uppercut while running; only in the code, not in jinx.atr
  float blastSlowing = 0.85f;
  float blastShotTime = 0.533f, blastRecoil = 8; // then the shot down pushes him up with this speed
  float diveTime = 2;              // of falling; then he dives instead of kicking
  float dropAttackDelay = 0.5f;    // no attack in the air for so long after that button let go of a wall (the setting has no name)

  float mass = 25, waterArea = 1.5f;       // how much the water slows him down depends on both
  float surfaceForce = 200;                // of a stroke
  float surfaceTurnSpeed = 125;
  float waterForce = 2000;                 // of swimming under water
  float fastWaterSpeed = 10;               // his animation is as fast as he is, up to this
  float waterTurnSpeed = 90, mostWaterTurnSpeed = 180; // slowly, and at full force
  float waterBank = 65;                    // how far he lies on his side when he turns
  float pitchBlend = 0.01f, mostPitchBlend = 0.025f; // part of the way up or down, 60 times a second
  static constexpr float shoreLeapAngle = 30; // at least between him and the shore, so that he leaps out of the water
  float shoreLeapSpeed = 4, shoreLeapTime = 0.3f; // after it: a push that gets weaker for so long

  // While something holds him: how fast his time runs, and how often he must turn the stick to get free, or until he struggles.
  // Without a turn for so many seconds he loses some of it again.
  float heldTime = 0.3f, breakValue = 10, struggleValue = 3, breakIncrease = 1, breakDecrease = 1, breakDecreaseTime = 0.5f;
  float shockedTime = 1.5f;
  float leastBurnRise = 13, mostBurnRise = 13, leastBurnSpeed = 5, mostBurnSpeed = 10; // of the jump when he touches fire
  float unhurtableTime = 3;                // after he was hurt
  float carrySpeed = 3, carryJumpSpeed = 11; // while he carries something
  float pushSpeed = 2;
  float hurtingFallSpeed = -10;            // falls of a second or more hurt if he is this fast at the end
  // Against a wall that he runs into with at least this speed, and looks at with not more than this angle
  float knockbackMinSpeed = 6, knockbackMaxAngle = 15, knockbackSpeed = 7, knockbackTime = 0.25f;
  float burningSpeed = 2;                  // how many times as fast he runs while his claws burn; only in the code
  float slideLeastSpeed = 3;
  float flinchSpeed = 8, flinchTime = 0.35f; // away from what hurt him, and how long until he stands

  float stoneGravity = 1.6f, stoneSpeed = 12, stoneSpeedUpTime = 2; // while he is made of stone; the first one is a factor
  float glideSpeed = 40, glideSpeedUp = 24;                         // the fastest, and how much faster the stick makes him in a second
  float glideSteepest = 80, glideTurnSpeed = 100;                   // degrees, and degrees per second
  float glideFallSpeed = -2.5f, glideClearance = 3;                 // he falls at least this fast; and only glides this high above the ground
  // The same as for usual swimming, with the power
  float leastTwitchTime = 10, mostTwitchTime = 15, worldTwitchChance = 50; // seconds between small movements while he stands; of 100
  float suitForce = 3800, suitTurnSpeed = 125, mostSuitTurnSpeed = 350, suitPitchBlend = 0.009f, mostSuitPitchBlend = 0.1f;
  float burstSpeed = 28, burstSteepest = 45.5f;                     // out of the water; and steeper than this only up, degrees
  float stoneSideControl = 0.25f, stoneDensity = 5;                 // how well he steers to the side in the air; the density of water is 1
  // CPlayerLookParameters: first-person look limits and turn rates (degrees, degrees/s)
  float lookPitchUp = 60, lookPitchDown = -60, lookPitchRate = 120, lookYawMax = 90, lookYawRate = 90;

  LedgeMoves ledge;
  ClimbMoves climb;
  AttackMoves attack;
  SwimMoves swim;

  std::string model;
  std::optional<BlinkNames> blink;
  struct Animation {
    std::string file;
    float speed = 1;
    float length = 0.5f; // in seconds; whoever loads the file sets this
    std::vector<VexxSound> sounds; // sorted by time
    ExpressionNames expressions;
    bool turnsHead = false; // he may look at things while it plays
  };
  std::array<Animation, kClips> clips;
  Transitions transitions; // from one animation to the next
  Animation& Get(Clip clip) { return clips[static_cast<std::size_t>(clip)]; }
  const Animation& Get(Clip clip) const { return clips[static_cast<std::size_t>(clip)]; }

  // Returns nothing, and a message in `error`, if these are not the settings of Vexx.
  // `own`: what a level says itself about him, which counts more. An example: he slides faster where a slide is long.
  static std::optional<VexxSettings> Read(const std::vector<TextPart>& file, std::string& error, bool ps2Prototype = false, const TextPart* own = nullptr);
  // Another file says what is heard with the same animations: that of the shadows in the small games.
  void TakeSounds(const std::vector<TextPart>& file);
};

} // namespace vexxed
